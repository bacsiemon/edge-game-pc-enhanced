#include "graphics/color_theme/theme_shared.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <unordered_map>
#include <vector>

namespace edgemod {

int GetLevelHeightTiles() {
    uint8_t* lvl = GetLevel();
    if (lvl == nullptr) return 4;
    uint8_t h = lvl[0x70];
    return (h >= 1) ? static_cast<int>(h) : 4;
}

static IDirect3DDevice9* GetD3DDevice() {
    uint8_t* renderer = GetRenderer();
    return (renderer != nullptr) ? *reinterpret_cast<IDirect3DDevice9**>(renderer + 0xcc) : nullptr;
}

struct CachedWallSubMesh {
    uint8_t*                sm          = nullptr;
    IDirect3DVertexBuffer9* vb          = nullptr;
    IDirect3DIndexBuffer9*  ib          = nullptr;
    uint32_t                numVerts    = 0;
    uint32_t                primCount   = 0;
    uint32_t                flags       = 0;
    uint32_t                stride      = 0;
    uint32_t                uvOff       = 0;
    bool                    hasWorldMat = false;
    float                   worldMat[16]{};
    IDirect3DVertexBuffer9* cleanVb        = nullptr;
    IDirect3DIndexBuffer9*  cleanIb        = nullptr;
    uint32_t                cleanNumVerts  = 0;
    uint32_t                cleanPrimCount = 0;
    std::vector<float>      cleanPos;
    std::vector<float>      origV;

    IDirect3DVertexBuffer9* ActiveVb() const { return (cleanVb != nullptr) ? cleanVb : vb; }
    uint32_t ActiveNumVerts() const { return (cleanVb != nullptr) ? cleanNumVerts : numVerts; }
};

static uint8_t* s_cachedLevelModel  = nullptr;
static int      s_cachedHeightTiles = 0;
static uint8_t  s_appliedWallGrad   = 0;
static std::vector<CachedWallSubMesh> s_wallSubMeshes;

void ReleaseWallSubMeshBuffers() {
    for (auto& entry : s_wallSubMeshes) {
        if (entry.cleanVb != nullptr) {
            entry.cleanVb->Release();
            entry.cleanVb = nullptr;
        }
        if (entry.cleanIb != nullptr) {
            entry.cleanIb->Release();
            entry.cleanIb = nullptr;
        }
    }
    s_wallSubMeshes.clear();
    s_cachedLevelModel = nullptr;
    s_cachedHeightTiles = 0;
    s_appliedWallGrad = 0;
}

static bool ValidateWallSubMeshesInPlace(
    uint8_t* nodePtr, const std::vector<CachedWallSubMesh>& cached, size_t& cursor
) {
    if (nodePtr == nullptr) return true;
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
                        if (h1 == kTexturesFolderHash && IsLevelWallHash(h0)) {
                            auto* vb = *reinterpret_cast<IDirect3DVertexBuffer9**>(sm + 0xa0);
                            uint32_t flags  = *reinterpret_cast<const uint32_t*>(sm + 0x80);
                            uint32_t stride = *reinterpret_cast<const uint32_t*>(sm + 0x84);
                            const uint8_t* p0 = *reinterpret_cast<const uint8_t* const*>(sm + 0x10);
                            const uint8_t* p1 = *reinterpret_cast<const uint8_t* const*>(sm + 0x14);
                            uint32_t numVerts = (p1 > p0) ? static_cast<uint32_t>((p1 - p0) / 12) : 0;
                            uint32_t uvOff = 12u + ((flags & 1u) ? 12u : 0u) + ((flags & 2u) ? 4u : 0u);
                            if (vb != nullptr && numVerts > 0 && (flags & 4u) != 0 && stride >= 20u && uvOff + 8u <= stride) {
                                if (cursor >= cached.size()) return false;
                                const CachedWallSubMesh& e = cached[cursor++];
                                if (e.sm != sm || e.vb != vb || e.numVerts != numVerts) {
                                    return false;
                                }
                            }
                        }
                    }
                }
                sm += 0xa8;
            }
        }
        if (!ValidateWallSubMeshesInPlace(node + 0xec, cached, cursor)) return false;
        node = *reinterpret_cast<uint8_t**>(node + 0xf4);
    }
    return true;
}

static void CollectLevelWallSubMeshes(uint8_t* rootModel, uint8_t* nodePtr, std::vector<CachedWallSubMesh>& out) {
    if (nodePtr == nullptr) return;
    uint8_t* node = *reinterpret_cast<uint8_t**>(nodePtr);
    while (node != nullptr) {
        using GetMeshFn = uint8_t*(__thiscall*)(void*);
        uint8_t* meshObj = (*reinterpret_cast<GetMeshFn**>(node))[1](node);
        if (meshObj != nullptr) {
            bool hasWm = false;
            float wmBuf[16]{};
            if (rootModel != nullptr) {
                uint32_t matIdx = *reinterpret_cast<const uint32_t*>(node + 0x19c);
                const float* wm = reinterpret_cast<const float*(__thiscall*)(void*, uint32_t)>(0x421830)(rootModel, matIdx);
                if (wm != nullptr && (std::fabs(wm[0]) + std::fabs(wm[1]) + std::fabs(wm[2])) > 1e-4f) {
                    std::memcpy(wmBuf, wm, sizeof(wmBuf));
                    hasWm = true;
                }
            }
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
                        if (h1 == kTexturesFolderHash && IsLevelWallHash(h0)) {
                            auto* vb = *reinterpret_cast<IDirect3DVertexBuffer9**>(sm + 0xa0);
                            auto* ib = *reinterpret_cast<IDirect3DIndexBuffer9**>(sm + 0xa4);
                            uint32_t flags     = *reinterpret_cast<const uint32_t*>(sm + 0x80);
                            uint32_t stride    = *reinterpret_cast<const uint32_t*>(sm + 0x84);
                            uint32_t primCount = *reinterpret_cast<const uint32_t*>(sm + 0x9c);
                            const uint8_t* p0 = *reinterpret_cast<const uint8_t* const*>(sm + 0x10);
                            const uint8_t* p1 = *reinterpret_cast<const uint8_t* const*>(sm + 0x14);
                            uint32_t numVerts = (p1 > p0) ? static_cast<uint32_t>((p1 - p0) / 12) : 0;
                            uint32_t uvOff = 12u + ((flags & 1u) ? 12u : 0u) + ((flags & 2u) ? 4u : 0u);
                            if (vb != nullptr && numVerts > 0 && (flags & 4u) != 0 && stride >= 20u && uvOff + 8u <= stride) {
                                CachedWallSubMesh info;
                                info.sm = sm;
                                info.vb = vb;
                                info.ib = ib;
                                info.numVerts = numVerts;
                                info.primCount = primCount;
                                info.flags = flags;
                                info.stride = stride;
                                info.uvOff = uvOff;
                                info.hasWorldMat = hasWm;
                                if (hasWm) {
                                    std::memcpy(info.worldMat, wmBuf, sizeof(wmBuf));
                                }
                                out.push_back(std::move(info));
                            }
                        }
                    }
                }
                sm += 0xa8;
            }
        }
        CollectLevelWallSubMeshes(rootModel, node + 0xec, out);
        node = *reinterpret_cast<uint8_t**>(node + 0xf4);
    }
}

struct WallVec3 { float x, y, z; };
struct WallSplitPt { float t; WallVec3 pos; };
struct WallBumperBox { float x0, y0, z0; };

static inline int32_t QuantizeWallCoord(float v) {
    return static_cast<int32_t>(std::lround(v * 100.0f));
}

static inline uint64_t PackWallCoordPair(int32_t a, int32_t b) {
    return (static_cast<uint64_t>(static_cast<uint32_t>(a)) << 32)
         | static_cast<uint64_t>(static_cast<uint32_t>(b));
}

struct WallSpatialIndex {
    std::unordered_map<uint64_t, std::vector<float>>   axisLines[3];
    std::unordered_map<int32_t, std::vector<WallVec3>> planePoints[3];

    void AddPoint(const float* p) {
        int32_t qx = QuantizeWallCoord(p[0]);
        int32_t qy = QuantizeWallCoord(p[1]);
        int32_t qz = QuantizeWallCoord(p[2]);
        axisLines[0][PackWallCoordPair(qy, qz)].push_back(p[0]);
        axisLines[1][PackWallCoordPair(qx, qz)].push_back(p[1]);
        axisLines[2][PackWallCoordPair(qx, qy)].push_back(p[2]);
        WallVec3 pt{p[0], p[1], p[2]};
        planePoints[0][qx].push_back(pt);
        planePoints[1][qy].push_back(pt);
        planePoints[2][qz].push_back(pt);
    }

    void Finalize() {
        for (int axis = 0; axis < 3; ++axis) {
            for (auto& kv : axisLines[axis]) {
                auto& vec = kv.second;
                std::sort(vec.begin(), vec.end());
                size_t dst = 0;
                for (float v : vec) {
                    if (dst == 0 || v - vec[dst - 1] > 1e-3f) vec[dst++] = v;
                }
                vec.resize(dst);
            }
            for (auto& kv : planePoints[axis]) {
                auto& vec = kv.second;
                std::sort(vec.begin(), vec.end(), [](const WallVec3& a, const WallVec3& b) {
                    if (std::fabs(a.x - b.x) > 1e-3f) return a.x < b.x;
                    if (std::fabs(a.y - b.y) > 1e-3f) return a.y < b.y;
                    return a.z < b.z;
                });
                size_t dst = 0;
                for (const WallVec3& v : vec) {
                    if (dst == 0
                        || std::fabs(v.x - vec[dst - 1].x) > 1e-3f
                        || std::fabs(v.y - vec[dst - 1].y) > 1e-3f
                        || std::fabs(v.z - vec[dst - 1].z) > 1e-3f) {
                        vec[dst++] = v;
                    }
                }
                vec.resize(dst);
            }
        }
    }

    bool FindEdgeSplits(const float* pA, const float* pB, std::vector<WallSplitPt>& out) const {
        out.clear();
        const bool same[3] = {
            std::fabs(pA[0] - pB[0]) < 1e-3f,
            std::fabs(pA[1] - pB[1]) < 1e-3f,
            std::fabs(pA[2] - pB[2]) < 1e-3f,
        };
        const int sameCount = (same[0] ? 1 : 0) + (same[1] ? 1 : 0) + (same[2] ? 1 : 0);

        if (sameCount == 2) {
            int axis = !same[0] ? 0 : (!same[1] ? 1 : 2);
            int o1 = (axis + 1) % 3;
            int o2 = (axis + 2) % 3;
            float vA = pA[axis], vB = pB[axis];
            float lo = (std::min)(vA, vB), hi = (std::max)(vA, vB);
            float denom = vB - vA;
            if (hi - lo <= 2e-3f || std::fabs(denom) <= 1e-6f) return false;

            int32_t q1 = QuantizeWallCoord(0.5f * (pA[o1] + pB[o1]));
            int32_t q2 = QuantizeWallCoord(0.5f * (pA[o2] + pB[o2]));
            int32_t keyA = (axis == 1) ? q2 : q1;
            int32_t keyB = (axis == 1) ? q1 : q2;
            auto it = axisLines[axis].find(PackWallCoordPair(keyA, keyB));
            if (it == axisLines[axis].end()) return false;

            const auto& coords = it->second;
            for (auto cur = std::upper_bound(coords.begin(), coords.end(), lo + 1e-3f);
                 cur != coords.end() && *cur < hi - 1e-3f; ++cur) {
                float coord = *cur;
                float t = std::clamp((coord - vA) / denom, 0.0f, 1.0f);
                WallVec3 pt{
                    pA[0] + (pB[0] - pA[0]) * t,
                    pA[1] + (pB[1] - pA[1]) * t,
                    pA[2] + (pB[2] - pA[2]) * t,
                };
                if (axis == 0) pt.x = coord;
                else if (axis == 1) pt.y = coord;
                else pt.z = coord;
                out.push_back({t, pt});
            }
            if (out.empty()) return false;
            if (vA > vB) std::reverse(out.begin(), out.end());
            return true;
        }

        if (sameCount == 1) {
            int constAxis = same[0] ? 0 : (same[1] ? 1 : 2);
            auto it = planePoints[constAxis].find(QuantizeWallCoord(0.5f * (pA[constAxis] + pB[constAxis])));
            if (it == planePoints[constAxis].end()) return false;

            float dx = pB[0] - pA[0], dy = pB[1] - pA[1], dz = pB[2] - pA[2];
            float len2 = dx * dx + dy * dy + dz * dz;
            if (len2 <= 1e-4f) return false;

            for (const WallVec3& v : it->second) {
                float vx = v.x - pA[0], vy = v.y - pA[1], vz = v.z - pA[2];
                float t = (vx * dx + vy * dy + vz * dz) / len2;
                if (t <= 0.001f || t >= 0.999f) continue;
                float ex = vx - dx * t, ey = vy - dy * t, ez = vz - dz * t;
                if (ex * ex + ey * ey + ez * ez < 1e-4f) {
                    out.push_back({t, v});
                }
            }
            if (out.empty()) return false;
            std::sort(out.begin(), out.end(), [](const WallSplitPt& a, const WallSplitPt& b) {
                return a.t < b.t;
            });
            return true;
        }
        return false;
    }
};

static void LerpWallVertex(
    const uint8_t* vA, const uint8_t* vB, float t, const WallVec3& exactPos,
    uint32_t flags, uint32_t stride, uint32_t uvOff, uint8_t* dst
) {
    std::memcpy(dst, vA, stride);
    auto* pD = reinterpret_cast<float*>(dst);
    pD[0] = exactPos.x;
    pD[1] = exactPos.y;
    pD[2] = exactPos.z;

    if ((flags & 1u) != 0u && stride >= 24u) {
        const float* nA = reinterpret_cast<const float*>(vA + 12u);
        const float* nB = reinterpret_cast<const float*>(vB + 12u);
        float nx = nA[0] + (nB[0] - nA[0]) * t;
        float ny = nA[1] + (nB[1] - nA[1]) * t;
        float nz = nA[2] + (nB[2] - nA[2]) * t;
        float len = std::sqrt(nx * nx + ny * ny + nz * nz);
        if (len > 1e-6f) {
            float inv = 1.0f / len;
            nx *= inv;
            ny *= inv;
            nz *= inv;
        }
        auto* nD = reinterpret_cast<float*>(dst + 12u);
        nD[0] = nx;
        nD[1] = ny;
        nD[2] = nz;
    }

    if ((flags & 2u) != 0u) {
        uint32_t colOff = 12u + ((flags & 1u) ? 12u : 0u);
        if (colOff + 4u <= stride) {
            for (uint32_t b = 0; b < 4u; ++b) {
                float cA = static_cast<float>(vA[colOff + b]);
                float cB = static_cast<float>(vB[colOff + b]);
                dst[colOff + b] = static_cast<uint8_t>(std::clamp(static_cast<int>(std::lround(cA + (cB - cA) * t)), 0, 255));
            }
        }
    }

    if ((flags & 4u) != 0u && uvOff + 8u <= stride) {
        const float* uvA = reinterpret_cast<const float*>(vA + uvOff);
        const float* uvB = reinterpret_cast<const float*>(vB + uvOff);
        auto* uvD = reinterpret_cast<float*>(dst + uvOff);
        uvD[0] = uvA[0] + (uvB[0] - uvA[0]) * t;
        uvD[1] = uvA[1] + (uvB[1] - uvA[1]) * t;
    }
}

static bool IsDegenerateWallTri(const float* p0, const float* p1, const float* p2) {
    float e1x = p1[0] - p0[0], e1y = p1[1] - p0[1], e1z = p1[2] - p0[2];
    float e2x = p2[0] - p0[0], e2y = p2[1] - p0[1], e2z = p2[2] - p0[2];
    float cx = e1y * e2z - e1z * e2y;
    float cy = e1z * e2x - e1x * e2z;
    float cz = e1x * e2y - e1y * e2x;
    return (cx * cx + cy * cy + cz * cz) < 1e-6f;
}

static bool IsHiddenBumperRecessTri(
    const float* p0, const float* p1, const float* p2,
    const float* m, const std::vector<WallBumperBox>& bumperBoxes
) {
    if (bumperBoxes.empty()) return false;
    const float* src[3] = {p0, p1, p2};
    float wx[3], wy[3], wz[3];
    for (int k = 0; k < 3; ++k) {
        wx[k] = src[k][0] * m[0] + src[k][1] * m[4] + src[k][2] * m[8]  + m[12];
        wy[k] = src[k][0] * m[1] + src[k][1] * m[5] + src[k][2] * m[9]  + m[13];
        wz[k] = src[k][0] * m[2] + src[k][1] * m[6] + src[k][2] * m[10] + m[14];
    }
    float minX = (std::min)({wx[0], wx[1], wx[2]}), maxX = (std::max)({wx[0], wx[1], wx[2]});
    float minY = (std::min)({wy[0], wy[1], wy[2]}), maxY = (std::max)({wy[0], wy[1], wy[2]});
    float minZ = (std::min)({wz[0], wz[1], wz[2]}), maxZ = (std::max)({wz[0], wz[1], wz[2]});
    constexpr float kEps = 0.25f;
    for (const auto& b : bumperBoxes) {
        if (minX >= b.x0 - kEps && maxX <= b.x0 + 30.0f + kEps
            && minY >= b.y0 - kEps && maxY <= b.y0 + 30.0f + kEps
            && minZ >= b.z0 - kEps && maxZ <= b.z0 + 30.0f + kEps) {
            if ((maxY - minY < kEps && std::fabs(minY - b.y0) < kEps)
                || (maxX - minX < kEps && std::fabs(minX - b.x0) < kEps)
                || (maxZ - minZ < kEps && std::fabs(minZ - b.z0) < kEps)) {
                return true;
            }
        }
    }
    return false;
}

static uint32_t WeldWallVertices(
    const std::vector<uint8_t>& srcVerts,
    const std::vector<uint32_t>& srcIndices,
    uint32_t stride,
    std::vector<uint8_t>& dstVerts,
    std::vector<uint32_t>& dstIndices
) {
    dstVerts.clear();
    dstVerts.reserve(srcVerts.size());
    dstIndices.resize(srcIndices.size());
    std::unordered_map<uint64_t, std::vector<uint32_t>> buckets;
    buckets.reserve(srcVerts.size() / stride);
    uint32_t weldedCount = 0u;

    for (size_t ii = 0; ii < srcIndices.size(); ++ii) {
        const uint8_t* vSrc = srcVerts.data() + static_cast<size_t>(srcIndices[ii]) * stride;
        uint64_t hv = 14695981039346656037ull;
        for (uint32_t b = 0; b < stride; ++b) {
            hv ^= vSrc[b];
            hv *= 1099511628211ull;
        }
        auto& bucket = buckets[hv];
        uint32_t found = UINT32_MAX;
        for (uint32_t cand : bucket) {
            if (std::memcmp(dstVerts.data() + static_cast<size_t>(cand) * stride, vSrc, stride) == 0) {
                found = cand;
                break;
            }
        }
        if (found == UINT32_MAX) {
            found = weldedCount++;
            const size_t oldSize = dstVerts.size();
            dstVerts.resize(oldSize + stride);
            std::memcpy(dstVerts.data() + oldSize, vSrc, stride);
            bucket.push_back(found);
        }
        dstIndices[ii] = found;
    }
    return weldedCount;
}

static void UploadCleanWallBuffers(
    IDirect3DDevice9* dev,
    CachedWallSubMesh& entry,
    DWORD fvf,
    const std::vector<uint8_t>& verts,
    uint32_t numVerts,
    const std::vector<uint32_t>& indices
) {
    IDirect3DVertexBuffer9* newVb = nullptr;
    IDirect3DIndexBuffer9*  newIb = nullptr;
    const bool use16 = (numVerts <= 65535u);
    const D3DFORMAT ibFmt = use16 ? D3DFMT_INDEX16 : D3DFMT_INDEX32;
    const UINT ibBytes = static_cast<UINT>(indices.size() * (use16 ? 2u : 4u));

    HRESULT hrVb = dev->CreateVertexBuffer(
        static_cast<UINT>(verts.size()), 0, fvf, D3DPOOL_MANAGED, &newVb, nullptr
    );
    HRESULT hrIb = SUCCEEDED(hrVb)
        ? dev->CreateIndexBuffer(ibBytes, 0, ibFmt, D3DPOOL_MANAGED, &newIb, nullptr)
        : E_FAIL;

    bool ok = false;
    if (SUCCEEDED(hrVb) && SUCCEEDED(hrIb) && newVb != nullptr && newIb != nullptr) {
        void* dstVb = nullptr;
        void* dstIb = nullptr;
        if (SUCCEEDED(newVb->Lock(0, 0, &dstVb, 0)) && dstVb != nullptr) {
            std::memcpy(dstVb, verts.data(), verts.size());
            newVb->Unlock();
            if (SUCCEEDED(newIb->Lock(0, 0, &dstIb, 0)) && dstIb != nullptr) {
                if (use16) {
                    auto* d16 = static_cast<uint16_t*>(dstIb);
                    for (size_t i = 0; i < indices.size(); ++i) d16[i] = static_cast<uint16_t>(indices[i]);
                } else {
                    std::memcpy(dstIb, indices.data(), ibBytes);
                }
                newIb->Unlock();
                ok = true;
            }
        }
    }

    if (!ok) {
        if (newVb != nullptr) newVb->Release();
        if (newIb != nullptr) newIb->Release();
        return;
    }

    entry.cleanVb = newVb;
    entry.cleanIb = newIb;
    entry.cleanNumVerts = numVerts;
    entry.cleanPrimCount = static_cast<uint32_t>(indices.size() / 3u);
    entry.cleanPos.resize(static_cast<size_t>(numVerts) * 3u);
    entry.origV.resize(numVerts);
    for (uint32_t vi = 0; vi < numVerts; ++vi) {
        const uint8_t* vptr = verts.data() + vi * entry.stride;
        const float* p = reinterpret_cast<const float*>(vptr);
        entry.cleanPos[vi * 3u + 0u] = p[0];
        entry.cleanPos[vi * 3u + 1u] = p[1];
        entry.cleanPos[vi * 3u + 2u] = p[2];
        entry.origV[vi] = *reinterpret_cast<const float*>(vptr + entry.uvOff + 4u);
    }
}

static void BuildCleanWallSubMeshes(IDirect3DDevice9* dev, std::vector<CachedWallSubMesh>& meshes) {
    if (dev == nullptr || meshes.empty()) return;

    struct RawMeshData {
        std::vector<uint8_t>  verts;
        std::vector<uint32_t> indices;
        DWORD                 fvf = 0;
        bool                  valid = false;
    };

    std::vector<WallBumperBox> bumperBoxes;
    if (uint8_t* lvl = GetLevel(); lvl != nullptr) {
        int16_t bumperCount = *reinterpret_cast<const int16_t*>(lvl + 0x0c);
        uint8_t* const* bumpers = *reinterpret_cast<uint8_t* const* const*>(lvl + 0x10);
        if (bumperCount > 0 && bumpers != nullptr) {
            bumperBoxes.reserve(static_cast<size_t>(bumperCount));
            for (int i = 0; i < bumperCount; ++i) {
                const uint8_t* b = bumpers[i];
                if (b == nullptr) continue;
                bumperBoxes.push_back({
                    static_cast<float>(*reinterpret_cast<const int32_t*>(b + 0x08)),
                    static_cast<float>(*reinterpret_cast<const int32_t*>(b + 0x10)),
                    static_cast<float>(*reinterpret_cast<const int32_t*>(b + 0x0c)),
                });
            }
        }
    }

    std::vector<RawMeshData> rawList(meshes.size());
    WallSpatialIndex spatial;

    for (size_t mi = 0; mi < meshes.size(); ++mi) {
        const auto& entry = meshes[mi];
        if (entry.vb == nullptr || entry.ib == nullptr || entry.numVerts < 3u || entry.primCount == 0u) continue;

        D3DVERTEXBUFFER_DESC vbDesc{};
        D3DINDEXBUFFER_DESC  ibDesc{};
        if (FAILED(entry.vb->GetDesc(&vbDesc)) || FAILED(entry.ib->GetDesc(&ibDesc))) continue;
        if (ibDesc.Format != D3DFMT_INDEX16 && ibDesc.Format != D3DFMT_INDEX32) continue;

        const size_t vbBytes = static_cast<size_t>(entry.numVerts) * entry.stride;
        const size_t idxCount = static_cast<size_t>(entry.primCount) * 3u;
        const size_t idxElemSize = (ibDesc.Format == D3DFMT_INDEX16) ? 2u : 4u;
        if (vbDesc.Size < vbBytes || ibDesc.Size < idxCount * idxElemSize) continue;

        void* vbPtr = nullptr;
        if (FAILED(entry.vb->Lock(0, 0, &vbPtr, D3DLOCK_READONLY)) || vbPtr == nullptr) continue;
        rawList[mi].verts.resize(vbBytes);
        std::memcpy(rawList[mi].verts.data(), vbPtr, vbBytes);
        entry.vb->Unlock();

        void* ibPtr = nullptr;
        if (FAILED(entry.ib->Lock(0, 0, &ibPtr, D3DLOCK_READONLY)) || ibPtr == nullptr) {
            rawList[mi].verts.clear();
            continue;
        }
        rawList[mi].indices.resize(idxCount);
        if (ibDesc.Format == D3DFMT_INDEX16) {
            const uint16_t* src = static_cast<const uint16_t*>(ibPtr);
            for (size_t i = 0; i < idxCount; ++i) rawList[mi].indices[i] = src[i];
        } else {
            const uint32_t* src = static_cast<const uint32_t*>(ibPtr);
            for (size_t i = 0; i < idxCount; ++i) rawList[mi].indices[i] = src[i];
        }
        entry.ib->Unlock();

        rawList[mi].fvf = vbDesc.FVF;
        rawList[mi].valid = true;

        for (uint32_t vi = 0; vi < entry.numVerts; ++vi) {
            spatial.AddPoint(reinterpret_cast<const float*>(rawList[mi].verts.data() + vi * entry.stride));
        }
    }
    spatial.Finalize();

    struct TriWork { uint32_t i0, i1, i2; uint8_t depth; };
    std::vector<TriWork>     work;
    std::vector<WallSplitPt> splits;
    std::vector<uint32_t>    splitVertIds;

    for (size_t mi = 0; mi < meshes.size(); ++mi) {
        if (!rawList[mi].valid) continue;
        auto& entry = meshes[mi];
        std::vector<uint8_t> workVerts = rawList[mi].verts;
        std::vector<uint32_t> rawOutIndices;
        rawOutIndices.reserve(rawList[mi].indices.size() + 512u);
        uint32_t curNumVerts = entry.numVerts;
        uint32_t modifiedCount = 0u;

        const size_t triCount = rawList[mi].indices.size() / 3u;
        for (size_t ti = 0; ti < triCount; ++ti) {
            uint32_t a0 = rawList[mi].indices[ti * 3u + 0u];
            uint32_t a1 = rawList[mi].indices[ti * 3u + 1u];
            uint32_t a2 = rawList[mi].indices[ti * 3u + 2u];
            if (a0 >= curNumVerts || a1 >= curNumVerts || a2 >= curNumVerts) continue;

            work.clear();
            work.push_back({a0, a1, a2, 0u});
            while (!work.empty()) {
                TriWork tw = work.back();
                work.pop_back();

                const float* tp0 = reinterpret_cast<const float*>(workVerts.data() + tw.i0 * entry.stride);
                const float* tp1 = reinterpret_cast<const float*>(workVerts.data() + tw.i1 * entry.stride);
                const float* tp2 = reinterpret_cast<const float*>(workVerts.data() + tw.i2 * entry.stride);
                if (IsDegenerateWallTri(tp0, tp1, tp2)) {
                    ++modifiedCount;
                    continue;
                }

                bool didSplit = false;
                if (tw.depth < 4u) {
                    const uint32_t triIdx[3] = {tw.i0, tw.i1, tw.i2};
                    for (int edge = 0; edge < 3; ++edge) {
                        uint32_t e0 = triIdx[edge];
                        uint32_t e1 = triIdx[(edge + 1) % 3];
                        uint32_t e2 = triIdx[(edge + 2) % 3];
                        const float* p0 = reinterpret_cast<const float*>(workVerts.data() + e0 * entry.stride);
                        const float* p1 = reinterpret_cast<const float*>(workVerts.data() + e1 * entry.stride);
                        if (!spatial.FindEdgeSplits(p0, p1, splits)) continue;

                        splitVertIds.clear();
                        splitVertIds.reserve(splits.size());
                        for (const WallSplitPt& sp : splits) {
                            uint32_t newIdx = curNumVerts++;
                            workVerts.resize(static_cast<size_t>(curNumVerts) * entry.stride);
                            LerpWallVertex(
                                workVerts.data() + e0 * entry.stride,
                                workVerts.data() + e1 * entry.stride,
                                sp.t, sp.pos, entry.flags, entry.stride, entry.uvOff,
                                workVerts.data() + newIdx * entry.stride
                            );
                            splitVertIds.push_back(newIdx);
                        }

                        uint32_t prev = e0;
                        for (uint32_t nid : splitVertIds) {
                            work.push_back({prev, nid, e2, static_cast<uint8_t>(tw.depth + 1u)});
                            prev = nid;
                        }
                        work.push_back({prev, e1, e2, static_cast<uint8_t>(tw.depth + 1u)});
                        ++modifiedCount;
                        didSplit = true;
                        break;
                    }
                }

                if (!didSplit) {
                    if (entry.hasWorldMat && IsHiddenBumperRecessTri(tp0, tp1, tp2, entry.worldMat, bumperBoxes)) {
                        ++modifiedCount;
                        continue;
                    }
                    rawOutIndices.push_back(tw.i0);
                    rawOutIndices.push_back(tw.i1);
                    rawOutIndices.push_back(tw.i2);
                }
            }
        }

        if (modifiedCount == 0u || rawOutIndices.empty()) continue;

        std::vector<uint8_t>  outVerts;
        std::vector<uint32_t> outIndices;
        uint32_t weldedNumVerts = WeldWallVertices(workVerts, rawOutIndices, entry.stride, outVerts, outIndices);
        UploadCleanWallBuffers(dev, entry, rawList[mi].fvf, outVerts, weldedNumVerts, outIndices);
    }
}

struct ScopedWallCleanSwap {
    struct Saved {
        uint8_t*                sm;
        IDirect3DVertexBuffer9* vb;
        IDirect3DIndexBuffer9*  ib;
        uint32_t                primCount;
        const void*             posBegin;
        const void*             posEnd;
    };
    static std::vector<Saved>& Scratch() {
        static std::vector<Saved> s_swapped;
        return s_swapped;
    }

    explicit ScopedWallCleanSwap(std::vector<CachedWallSubMesh>& meshes) {
        auto& swapped = Scratch();
        swapped.clear();
        if (swapped.capacity() < meshes.size()) {
            swapped.reserve(meshes.size());
        }
        for (auto& entry : meshes) {
            if (entry.sm == nullptr || entry.cleanVb == nullptr || entry.cleanIb == nullptr || entry.cleanPos.empty()) {
                continue;
            }
            swapped.push_back({
                entry.sm,
                *reinterpret_cast<IDirect3DVertexBuffer9**>(entry.sm + 0xa0),
                *reinterpret_cast<IDirect3DIndexBuffer9**>(entry.sm + 0xa4),
                *reinterpret_cast<uint32_t*>(entry.sm + 0x9c),
                *reinterpret_cast<const void**>(entry.sm + 0x10),
                *reinterpret_cast<const void**>(entry.sm + 0x14),
            });
            *reinterpret_cast<IDirect3DVertexBuffer9**>(entry.sm + 0xa0) = entry.cleanVb;
            *reinterpret_cast<IDirect3DIndexBuffer9**>(entry.sm + 0xa4)  = entry.cleanIb;
            *reinterpret_cast<uint32_t*>(entry.sm + 0x9c)                = entry.cleanPrimCount;
            *reinterpret_cast<const void**>(entry.sm + 0x10)             = entry.cleanPos.data();
            *reinterpret_cast<const void**>(entry.sm + 0x14)             = entry.cleanPos.data() + entry.cleanPos.size();
        }
    }

    ~ScopedWallCleanSwap() {
        auto& swapped = Scratch();
        for (const auto& sv : swapped) {
            *reinterpret_cast<IDirect3DVertexBuffer9**>(sv.sm + 0xa0) = sv.vb;
            *reinterpret_cast<IDirect3DIndexBuffer9**>(sv.sm + 0xa4)  = sv.ib;
            *reinterpret_cast<uint32_t*>(sv.sm + 0x9c)                = sv.primCount;
            *reinterpret_cast<const void**>(sv.sm + 0x10)             = sv.posBegin;
            *reinterpret_cast<const void**>(sv.sm + 0x14)             = sv.posEnd;
        }
        swapped.clear();
    }
};

struct PreviewPlanetVert {
    float x, y, z, u, v;
};


static void AddPreviewPlanetBox(
    std::vector<PreviewPlanetVert>& out, float cx, float topY, float cz, float halfW, float height
) {
    float x0 = cx - halfW, x1 = cx + halfW;
    float z0 = cz - halfW, z1 = cz + halfW;
    float y0 = topY - height, y1 = topY;

    // Top face (+Y): solid top band across PC and Mobile/Java (x=56..63)
    out.push_back({x0, y1, z0, 0.91f, 0.05f});
    out.push_back({x1, y1, z0, 0.98f, 0.05f});
    out.push_back({x1, y1, z1, 0.98f, 0.95f});
    out.push_back({x0, y1, z0, 0.91f, 0.05f});
    out.push_back({x1, y1, z1, 0.98f, 0.95f});
    out.push_back({x0, y1, z1, 0.91f, 0.95f});

    // Left face (+Z): left band u in [0.05, 0.38], v = 0.02 top -> 0.98 bottom
    out.push_back({x0, y1, z1, 0.05f, 0.02f});
    out.push_back({x1, y1, z1, 0.38f, 0.02f});
    out.push_back({x1, y0, z1, 0.38f, 0.98f});
    out.push_back({x0, y1, z1, 0.05f, 0.02f});
    out.push_back({x1, y0, z1, 0.38f, 0.98f});
    out.push_back({x0, y0, z1, 0.05f, 0.98f});

    // Right face (+X): mid band u in [0.55, 0.70], v = 0.02 top -> 0.98 bottom
    out.push_back({x1, y1, z1, 0.55f, 0.02f});
    out.push_back({x1, y1, z0, 0.70f, 0.02f});
    out.push_back({x1, y0, z0, 0.70f, 0.98f});
    out.push_back({x1, y1, z1, 0.55f, 0.02f});
    out.push_back({x1, y0, z0, 0.70f, 0.98f});
    out.push_back({x1, y0, z1, 0.55f, 0.98f});
}

struct ScopedPreviewPlanetD3DState {
    IDirect3DDevice9* dev = nullptr;
    D3DMATRIX         world{};
    DWORD             fvf = 0;
    IDirect3DVertexShader9* vs = nullptr;
    IDirect3DPixelShader9*  ps = nullptr;
    IDirect3DBaseTexture9*  tex0 = nullptr;
    DWORD             rsLighting = FALSE, rsAlphaBlend = FALSE, rsAlphaTest = FALSE, rsFog = FALSE;
    DWORD             rsSpecular = FALSE, rsStencil = FALSE, rsZEnable = TRUE, rsZWrite = TRUE;
    DWORD             rsCull = D3DCULL_CCW, rsDepthBias = 0, rsSlopeBias = 0;
    DWORD             tssColorOp = 0, tssColorArg1 = 0, tssAlphaOp = 0, tssTexXform = 0, tssTexCoordIdx = 0;
    DWORD             tss1ColorOp = 0, tss1AlphaOp = 0;
    DWORD             smpAddrU = 0, smpAddrV = 0, smpMag = 0, smpMin = 0, smpMip = 0;

    explicit ScopedPreviewPlanetD3DState(IDirect3DDevice9* d, IDirect3DTexture9* tex) : dev(d) {
        if (dev == nullptr) return;
        dev->GetTransform(D3DTS_WORLD, &world);
        dev->GetFVF(&fvf);
        dev->GetVertexShader(&vs);
        dev->GetPixelShader(&ps);
        dev->GetTexture(0, &tex0);
        dev->GetRenderState(D3DRS_LIGHTING, &rsLighting);
        dev->GetRenderState(D3DRS_ALPHABLENDENABLE, &rsAlphaBlend);
        dev->GetRenderState(D3DRS_ALPHATESTENABLE, &rsAlphaTest);
        dev->GetRenderState(D3DRS_FOGENABLE, &rsFog);
        dev->GetRenderState(D3DRS_SPECULARENABLE, &rsSpecular);
        dev->GetRenderState(D3DRS_STENCILENABLE, &rsStencil);
        dev->GetRenderState(D3DRS_ZENABLE, &rsZEnable);
        dev->GetRenderState(D3DRS_ZWRITEENABLE, &rsZWrite);
        dev->GetRenderState(D3DRS_CULLMODE, &rsCull);
        dev->GetRenderState(D3DRS_DEPTHBIAS, &rsDepthBias);
        dev->GetRenderState(D3DRS_SLOPESCALEDEPTHBIAS, &rsSlopeBias);
        dev->GetTextureStageState(0, D3DTSS_COLOROP, &tssColorOp);
        dev->GetTextureStageState(0, D3DTSS_COLORARG1, &tssColorArg1);
        dev->GetTextureStageState(0, D3DTSS_ALPHAOP, &tssAlphaOp);
        dev->GetTextureStageState(0, D3DTSS_TEXTURETRANSFORMFLAGS, &tssTexXform);
        dev->GetTextureStageState(0, D3DTSS_TEXCOORDINDEX, &tssTexCoordIdx);
        dev->GetTextureStageState(1, D3DTSS_COLOROP, &tss1ColorOp);
        dev->GetTextureStageState(1, D3DTSS_ALPHAOP, &tss1AlphaOp);
        dev->GetSamplerState(0, D3DSAMP_ADDRESSU, &smpAddrU);
        dev->GetSamplerState(0, D3DSAMP_ADDRESSV, &smpAddrV);
        dev->GetSamplerState(0, D3DSAMP_MAGFILTER, &smpMag);
        dev->GetSamplerState(0, D3DSAMP_MINFILTER, &smpMin);
        dev->GetSamplerState(0, D3DSAMP_MIPFILTER, &smpMip);

        static constexpr D3DMATRIX kIdentity = {
            1.0f, 0.0f, 0.0f, 0.0f,
            0.0f, 1.0f, 0.0f, 0.0f,
            0.0f, 0.0f, 1.0f, 0.0f,
            0.0f, 0.0f, 0.0f, 1.0f
        };
        dev->SetTransform(D3DTS_WORLD, &kIdentity);
        dev->SetFVF(D3DFVF_XYZ | D3DFVF_TEX1);
        dev->SetVertexShader(nullptr);
        dev->SetPixelShader(nullptr);
        dev->SetTexture(0, tex);
        dev->SetRenderState(D3DRS_LIGHTING, FALSE);
        dev->SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE);
        dev->SetRenderState(D3DRS_ALPHATESTENABLE, FALSE);
        dev->SetRenderState(D3DRS_FOGENABLE, FALSE);
        dev->SetRenderState(D3DRS_SPECULARENABLE, FALSE);
        dev->SetRenderState(D3DRS_STENCILENABLE, FALSE);
        dev->SetRenderState(D3DRS_ZENABLE, TRUE);
        dev->SetRenderState(D3DRS_ZWRITEENABLE, TRUE);
        dev->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE);
        dev->SetRenderState(D3DRS_DEPTHBIAS, 0);
        dev->SetRenderState(D3DRS_SLOPESCALEDEPTHBIAS, 0);
        dev->SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_SELECTARG1);
        dev->SetTextureStageState(0, D3DTSS_COLORARG1, D3DTA_TEXTURE);
        dev->SetTextureStageState(0, D3DTSS_ALPHAOP, D3DTOP_DISABLE);
        dev->SetTextureStageState(0, D3DTSS_TEXTURETRANSFORMFLAGS, D3DTTFF_DISABLE);
        dev->SetTextureStageState(0, D3DTSS_TEXCOORDINDEX, 0);
        dev->SetTextureStageState(1, D3DTSS_COLOROP, D3DTOP_DISABLE);
        dev->SetTextureStageState(1, D3DTSS_ALPHAOP, D3DTOP_DISABLE);
        dev->SetSamplerState(0, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP);
        dev->SetSamplerState(0, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP);
        dev->SetSamplerState(0, D3DSAMP_MAGFILTER, D3DTEXF_LINEAR);
        dev->SetSamplerState(0, D3DSAMP_MINFILTER, D3DTEXF_LINEAR);
        dev->SetSamplerState(0, D3DSAMP_MIPFILTER, D3DTEXF_NONE);
    }

    ~ScopedPreviewPlanetD3DState() {
        if (dev == nullptr) return;
        dev->SetTransform(D3DTS_WORLD, &world);
        dev->SetFVF(fvf);
        dev->SetVertexShader(vs);
        dev->SetPixelShader(ps);
        dev->SetTexture(0, tex0);
        if (vs != nullptr) vs->Release();
        if (ps != nullptr) ps->Release();
        if (tex0 != nullptr) tex0->Release();
        dev->SetRenderState(D3DRS_LIGHTING, rsLighting);
        dev->SetRenderState(D3DRS_ALPHABLENDENABLE, rsAlphaBlend);
        dev->SetRenderState(D3DRS_ALPHATESTENABLE, rsAlphaTest);
        dev->SetRenderState(D3DRS_FOGENABLE, rsFog);
        dev->SetRenderState(D3DRS_SPECULARENABLE, rsSpecular);
        dev->SetRenderState(D3DRS_STENCILENABLE, rsStencil);
        dev->SetRenderState(D3DRS_ZENABLE, rsZEnable);
        dev->SetRenderState(D3DRS_ZWRITEENABLE, rsZWrite);
        dev->SetRenderState(D3DRS_CULLMODE, rsCull);
        dev->SetRenderState(D3DRS_DEPTHBIAS, rsDepthBias);
        dev->SetRenderState(D3DRS_SLOPESCALEDEPTHBIAS, rsSlopeBias);
        dev->SetTextureStageState(0, D3DTSS_COLOROP, tssColorOp);
        dev->SetTextureStageState(0, D3DTSS_COLORARG1, tssColorArg1);
        dev->SetTextureStageState(0, D3DTSS_ALPHAOP, tssAlphaOp);
        dev->SetTextureStageState(0, D3DTSS_TEXTURETRANSFORMFLAGS, tssTexXform);
        dev->SetTextureStageState(0, D3DTSS_TEXCOORDINDEX, tssTexCoordIdx);
        dev->SetTextureStageState(1, D3DTSS_COLOROP, tss1ColorOp);
        dev->SetTextureStageState(1, D3DTSS_ALPHAOP, tss1AlphaOp);
        dev->SetSamplerState(0, D3DSAMP_ADDRESSU, smpAddrU);
        dev->SetSamplerState(0, D3DSAMP_ADDRESSV, smpAddrV);
        dev->SetSamplerState(0, D3DSAMP_MAGFILTER, smpMag);
        dev->SetSamplerState(0, D3DSAMP_MINFILTER, smpMin);
        dev->SetSamplerState(0, D3DSAMP_MIPFILTER, smpMip);
        OnColorThemeChanged();
    }
};

static void RenderPreviewTopPlanets(IDirect3DDevice9* dev) {
    if (dev == nullptr) return;
    uint8_t* lvl = GetLevel();
    uint8_t themeIdx = (lvl != nullptr) ? (lvl[0x6c] & 3u) : 0u;
    const CustomThemeSettings eff = GetEffectiveTheme();
    IDirect3DTexture9* tex = GetPreviewPlanetD3DTex(dev, themeIdx, eff.planets);
    if (tex == nullptr) return;

    struct TopPlanetSpec { float cx, topY, cz, halfW, height; };
    static constexpr TopPlanetSpec kTopPlanets[7] = {
        {-147.4f,  -7.7f,  142.9f, 22.0f, 220.0f},
        {-125.3f,   7.0f,   54.1f, 27.0f, 250.0f},
        { -93.4f,  19.4f,  -24.8f, 24.0f, 250.0f},
        { -41.6f,  21.6f,  -96.2f, 26.0f, 260.0f},
        {  43.3f,  27.0f, -134.5f, 25.0f, 250.0f},
        { 118.1f,  10.5f, -158.2f, 23.0f, 230.0f},
        { 180.6f,  -6.0f, -169.6f, 20.0f, 210.0f},
    };

    static std::vector<PreviewPlanetVert> s_verts;
    if (s_verts.empty()) {
        s_verts.reserve(7 * 18);
        for (const auto& p : kTopPlanets) {
            AddPreviewPlanetBox(s_verts, p.cx, p.topY, p.cz, p.halfW, p.height);
        }
    }

    ScopedPreviewPlanetD3DState guard(dev, tex);
    dev->DrawPrimitiveUP(
        D3DPT_TRIANGLELIST, static_cast<UINT>(s_verts.size() / 3u), s_verts.data(), sizeof(PreviewPlanetVert)
    );
}

static void __fastcall Hook_StaticLevelRender(uint8_t* model, void*, int arg) {
    using OrigFn = void(__thiscall*)(void*, int);
    auto orig = reinterpret_cast<OrigFn>(0x421460);
    MotionBlurEntityScope mbScope(model, false);
    if (model == nullptr) {
        ReleaseWallSubMeshBuffers();
        orig(model, arg);
        return;
    }

    IDirect3DDevice9* dev = GetD3DDevice();
    ReleaseCachedTexturesOnDeviceChange(dev);

    int heightTiles = GetLevelHeightTiles();
    bool cacheValid = (model == s_cachedLevelModel) && (heightTiles == s_cachedHeightTiles);
    if (cacheValid) {
        size_t cursor = 0;
        if (!ValidateWallSubMeshesInPlace(model, s_wallSubMeshes, cursor) || cursor != s_wallSubMeshes.size()) {
            cacheValid = false;
        }
    }

    if (!cacheValid) {
        std::vector<CachedWallSubMesh> live;
        CollectLevelWallSubMeshes(model, model, live);
        ReleaseWallSubMeshBuffers();
        s_wallSubMeshes = std::move(live);
        BuildCleanWallSubMeshes(dev, s_wallSubMeshes);
        for (auto& entry : s_wallSubMeshes) {
            IDirect3DVertexBuffer9* activeVb = entry.ActiveVb();
            uint32_t activeNumVerts = entry.ActiveNumVerts();
            if (entry.origV.size() == activeNumVerts) continue;
            void* ptr = nullptr;
            if (activeVb != nullptr && SUCCEEDED(activeVb->Lock(0, 0, &ptr, D3DLOCK_READONLY)) && ptr != nullptr) {
                entry.origV.resize(activeNumVerts);
                const uint8_t* vptr = static_cast<const uint8_t*>(ptr);
                for (uint32_t i = 0; i < activeNumVerts; ++i) {
                    entry.origV[i] = *reinterpret_cast<const float*>(vptr + i * entry.stride + entry.uvOff + 4u);
                }
                activeVb->Unlock();
            }
        }
        s_cachedLevelModel = model;
        s_cachedHeightTiles = heightTiles;
        s_appliedWallGrad = 0;
    }

    uint8_t wantWallGrad = GetEffectiveTheme().wallGradient;
    if (s_appliedWallGrad != wantWallGrad && !s_wallSubMeshes.empty()) {
        float span = (static_cast<float>(heightTiles) - 0.5f) * 10.0f;
        if (span < 10.0f) span = 10.0f;
        for (auto& entry : s_wallSubMeshes) {
            IDirect3DVertexBuffer9* activeVb = entry.ActiveVb();
            uint32_t activeNumVerts = entry.ActiveNumVerts();
            if (activeVb == nullptr || entry.origV.size() != activeNumVerts) continue;
            void* ptr = nullptr;
            if (SUCCEEDED(activeVb->Lock(0, 0, &ptr, 0)) && ptr != nullptr) {
                uint8_t* basePtr = static_cast<uint8_t*>(ptr);
                for (uint32_t i = 0; i < activeNumVerts; ++i) {
                    uint8_t* vptr = basePtr + i * entry.stride;
                    if (wantWallGrad != 0u) {
                        float y = *reinterpret_cast<const float*>(vptr + 4u);
                        float u = *reinterpret_cast<const float*>(vptr + entry.uvOff);
                        if (u < 0.5f) {
                            float t = std::clamp((y + 17.5f) / span, 0.0f, 1.0f);
                            float vNew = std::clamp(1.0f - t, 0.002f, 0.998f);
                            *reinterpret_cast<float*>(vptr + entry.uvOff + 4u) = vNew;
                        }
                    } else {
                        *reinterpret_cast<float*>(vptr + entry.uvOff + 4u) = entry.origV[i];
                    }
                }
                activeVb->Unlock();
            }
        }
        s_appliedWallGrad = wantWallGrad;
    }

    {
        ScopedWallCleanSwap cleanSwap(s_wallSubMeshes);
        orig(model, arg);
    }

    if (IsGraphicsPreviewActive()) {
        RenderPreviewTopPlanets(dev);
    }
}

void __cdecl Hook_SetHeightUV(void* model, int y) {
    float vScale = 1.0f;
    float vOff = 0.0f;
    if (GetEffectiveTheme().wallGradient == 0u) {
        vOff = static_cast<float>(-static_cast<double>(y) * (1.0 / 120.0));
    } else {
        int hTiles = GetLevelHeightTiles();
        float H = (static_cast<float>(hTiles) - 0.5f) * 30.0f;
        if (H < 30.0f) H = 30.0f;
        vScale = 120.0f / H;
        vOff   = 1.0f - (static_cast<float>(y) + 105.0f) / H;
    }

    float mat[16] = {
        1.0f, 0.0f,   0.0f, 0.0f,
        0.0f, vScale, 0.0f, 0.0f,
        0.0f, vOff,   1.0f, 0.0f,
        0.0f, vOff,   0.0f, 1.0f
    };
    reinterpret_cast<void(__cdecl*)(void*, const float*)>(0x495a70)(model, mat);
}

static void __declspec(naked) Hook_MaterialColorOp() {
    // Replaces `mov edx, [esi+0x1c]; mov edx, [edx+edi*8+8]` at 0x4372d9..0x4372df (7B).
    // Preserves eax, ebx, esi, edi, ebp; returns desired D3DTSS_COLOROP in edx.
    __asm {
        cmp byte ptr [g_prismMatOverride], 0
        jne prism_op
        mov edx, dword ptr [esi + 0x1c]
        mov edx, dword ptr [edx + edi*8 + 8]
        ret
    prism_op:
        mov edx, 3 // D3DTOP_SELECTARG2
        ret
    }
}

static bool SubMeshBindsFlickeringStar(const uint8_t* sm) {
    if (sm == nullptr) return false;
    const uint8_t* mat = *reinterpret_cast<const uint8_t* const*>(sm + 0x04);
    if (mat == nullptr) return false;
    uint8_t* const* texBegin = *reinterpret_cast<uint8_t* const* const*>(mat + 0x0c);
    uint8_t* const* texEnd   = *reinterpret_cast<uint8_t* const* const*>(mat + 0x10);
    if (texBegin == nullptr || texBegin >= texEnd || texBegin[0] == nullptr) return false;
    const uint8_t* tex = texBegin[0];
    return (*reinterpret_cast<const uint32_t*>(tex + 0x08) == kTexturesFolderHash)
        && (*reinterpret_cast<const uint32_t*>(tex + 0x04) == kFlickeringStarHash);
}

struct SkyboxSavedMesh {
    uint8_t*  meshObj;
    uint8_t*  origSmBegin;
    uint32_t* stageColorOpPtr;
    uint32_t  origColorOp;
};

static void CollectSkyboxMeshes(const uint8_t* nodePtr, SkyboxSavedMesh* out, int* count, int maxCount) {
    if (nodePtr == nullptr || out == nullptr || count == nullptr || *count >= maxCount) return;
    const uint8_t* node = *reinterpret_cast<const uint8_t* const*>(nodePtr);
    while (node != nullptr && *count < maxCount) {
        using GetMeshFn = uint8_t*(__thiscall*)(const void*);
        uint8_t* meshObj = (*reinterpret_cast<GetMeshFn* const*>(node))[1](node);
        if (meshObj != nullptr) {
            uint8_t* smBegin = *reinterpret_cast<uint8_t**>(meshObj + 0x1d0);
            uint8_t* smEnd   = *reinterpret_cast<uint8_t**>(meshObj + 0x1d4);
            if (smBegin != nullptr && smEnd == smBegin + 2u * 0xa8u
                && SubMeshBindsFlickeringStar(smBegin)
                && SubMeshBindsFlickeringStar(smBegin + 0xa8u)) {
                SkyboxSavedMesh saved{};
                saved.meshObj = meshObj;
                saved.origSmBegin = smBegin;
                uint8_t* sub1 = smBegin + 0xa8u;
                uint8_t* mat = *reinterpret_cast<uint8_t**>(sub1 + 0x04);
                if (mat != nullptr) {
                    uint8_t* stages    = *reinterpret_cast<uint8_t**>(mat + 0x1c);
                    uint8_t* stagesEnd = *reinterpret_cast<uint8_t**>(mat + 0x20);
                    if (stages != nullptr && stagesEnd >= stages + 0x10u) {
                        saved.stageColorOpPtr = reinterpret_cast<uint32_t*>(stages + 0x08);
                        saved.origColorOp = *saved.stageColorOpPtr;
                    }
                }
                out[*count] = saved;
                (*count)++;
            }
        }
        CollectSkyboxMeshes(node + 0xec, out, count, maxCount);
        node = *reinterpret_cast<const uint8_t* const*>(node + 0xf4);
    }
}

void __cdecl RenderThemedSkybox(const uint8_t* renderer, void (__cdecl* origRender)(const uint8_t*)) {
    if (origRender == nullptr) return;
    if (renderer == nullptr) {
        origRender(renderer);
        return;
    }
    const CustomThemeSettings eff = GetEffectiveTheme();
    if (eff.stars == 0u) {
        origRender(renderer);
        return;
    }

    const uint8_t* skyModel = *reinterpret_cast<const uint8_t* const*>(renderer + 0x58);
    if (skyModel == nullptr) {
        origRender(renderer);
        return;
    }

    SkyboxSavedMesh saved[4]{};
    int savedCount = 0;
    CollectSkyboxMeshes(skyModel, saved, &savedCount, 4);

    for (int i = 0; i < savedCount; ++i) {
        *reinterpret_cast<uint8_t**>(saved[i].meshObj + 0x1d0) = saved[i].origSmBegin + 0xa8u;
        if (saved[i].stageColorOpPtr != nullptr) {
            *saved[i].stageColorOpPtr = 2u; // D3DTOP_SELECTARG1 (texture only, ignores Sub[1] dark/black vertex colors)
        }
    }

    IDirect3DDevice9* d3dDev = *reinterpret_cast<IDirect3DDevice9* const*>(renderer + 0xcc);
    DWORD savedColorArg1 = D3DTA_TEXTURE;
    bool hasColorArg1 = false;
    if (d3dDev != nullptr) {
        hasColorArg1 = SUCCEEDED(d3dDev->GetTextureStageState(0, D3DTSS_COLORARG1, &savedColorArg1));
        d3dDev->SetTextureStageState(0, D3DTSS_COLORARG1, D3DTA_TEXTURE);
    }

    g_inSkyboxStarRender = true;
    OnColorThemeChanged();
    origRender(renderer);
    g_inSkyboxStarRender = false;
    OnColorThemeChanged();

    if (d3dDev != nullptr && hasColorArg1) {
        d3dDev->SetTextureStageState(0, D3DTSS_COLORARG1, savedColorArg1);
    }
    for (int i = 0; i < savedCount; ++i) {
        if (saved[i].stageColorOpPtr != nullptr) {
            *saved[i].stageColorOpPtr = saved[i].origColorOp;
        }
        *reinterpret_cast<uint8_t**>(saved[i].meshObj + 0x1d0) = saved[i].origSmBegin;
    }
}


} // namespace edgemod

void RegisterColorThemeWorld() {
    using namespace edgemod;

    // 5. WorldScreen::render static level Model::render (0x47b220, 5B)
    static const uint8_t exStaticLvl[5] = {0xe8, 0x3b, 0x62, 0xfa, 0xff};
    RegRelCall(0x47b220, exStaticLvl, 5, 5, &Hook_StaticLevelRender);

    // 6. SetHeightUV (0x495bb0..0x495bb5, 6B -> jmp)
    static const uint8_t exSetHeightUv[6] = {0x55, 0x8b, 0xec, 0x83, 0xec, 0x40};
    RegRelJmp(0x495bb0, exSetHeightUv, 6, 6, &Hook_SetHeightUV, 0x90);

    // 7. Material::apply D3DTSS_COLOROP (0x4372d9..0x4372df, 7B -> call + nop)
    static const uint8_t exMatColorOp[7] = {0x8b, 0x56, 0x1c, 0x8b, 0x54, 0xfa, 0x08};
    RegRelCall(0x4372d9, exMatColorOp, 7, 7, &Hook_MaterialColorOp, 0x90);

}
