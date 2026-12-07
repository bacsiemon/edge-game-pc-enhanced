#include "graphics/color_theme/theme_shared.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <vector>

namespace edgemod {

static inline IDirect3DDevice9* GetD3DDevice() {
    return GetThemeD3DDevice();
}

struct BumperAnimState {
    bool roofActive = false;
    float roofElapsed = 0.0f;
    uint32_t roofLastTriggerFrame = 0xffffffffu;

    bool sideActive[4] = {};
    float sideElapsed[4] = {};
    uint32_t sideLastTriggerFrame[4] = {0xffffffffu, 0xffffffffu, 0xffffffffu, 0xffffffffu};
};

static const uint8_t*             g_bumperFlashLevel = nullptr;
static uint32_t                   g_bumperFlashLastWsFrame = 0;
static std::vector<BumperAnimState> g_bumperAnimStates;

constexpr float kBumperFlashAttackSec = 0.033f;
constexpr float kBumperFlashDecaySec  = 0.167f;
constexpr float kBumperFlashTotalSec  = kBumperFlashAttackSec + kBumperFlashDecaySec; // 0.200s (6 ticks @ 30 Hz)
constexpr float kBumperFlashMaxAlpha  = 138.0f; // 255 - 0x75, matching PC 0xff757575 peak darkening
constexpr float kBumperSideTotalSec   = 0.200f; // 6 active ticks (states 1..6 @ 30 Hz)

static uint8_t* GetBumperRoofFlashNode(const uint8_t* roofMesh) {
    if (roofMesh == nullptr) return nullptr;
    const uint8_t* root = *reinterpret_cast<const uint8_t* const*>(roofMesh + 0x00);
    if (root == nullptr) return nullptr;
    const uint8_t* staticRoof = *reinterpret_cast<const uint8_t* const*>(root + 0xec);
    if (staticRoof == nullptr) return nullptr;
    return *reinterpret_cast<uint8_t* const*>(staticRoof + 0xf4);
}

static float EvalBumperFlashIntensity(float elapsed) {
    if (elapsed <= 0.0f || elapsed >= kBumperFlashTotalSec) return 0.0f;
    if (elapsed < kBumperFlashAttackSec) {
        float u = elapsed / kBumperFlashAttackSec;
        return u * u * (3.0f - 2.0f * u);
    }
    float inv = (kBumperFlashTotalSec - elapsed) / kBumperFlashDecaySec;
    return inv * inv * (3.0f - 2.0f * inv);
}

static float SmoothStep01(float u) {
    u = std::clamp(u, 0.0f, 1.0f);
    return u * u * (3.0f - 2.0f * u);
}

static BumperAnimState* UpdateBumperAnimState(const uint8_t* bumper, uint8_t bumperStyle) {
    uint8_t* lvl      = GetLevel();
    uint8_t* ws       = GetWorldScreen();
    uint8_t* sm       = GetScreenMgr();
    uint8_t* renderer = GetRenderer();
    if (bumper == nullptr || lvl == nullptr || ws == nullptr || renderer == nullptr) return nullptr;

    int16_t bumperId = *reinterpret_cast<const int16_t*>(bumper + 0x00);
    const uint8_t* interpState = *reinterpret_cast<const uint8_t* const*>(lvl + 0xb0);
    if (interpState == nullptr) return nullptr;

    int32_t count = *reinterpret_cast<const int32_t*>(interpState + 0x04);
    const int32_t* cmds = *reinterpret_cast<const int32_t* const*>(interpState + 0x08);
    if (count <= 0 || cmds == nullptr || bumperId < 0 || bumperId >= count) return nullptr;

    uint32_t wsFrame = *reinterpret_cast<const uint32_t*>(ws + 0x04);
    if (lvl != g_bumperFlashLevel || g_bumperAnimStates.size() != static_cast<size_t>(count) ||
        wsFrame < g_bumperFlashLastWsFrame) {
        g_bumperAnimStates.assign(static_cast<size_t>(count), BumperAnimState{});
    }
    g_bumperFlashLevel = lvl;
    g_bumperFlashLastWsFrame = wsFrame;

    bool paused = (sm != nullptr && *reinterpret_cast<const uint32_t*>(sm + 0x50) == 0x12u);
    float dt = paused ? 0.0f : std::clamp(*reinterpret_cast<const float*>(renderer + 0x08), 0.0f, 0.1f);

    BumperAnimState& st = g_bumperAnimStates[static_cast<size_t>(bumperId)];

    int32_t roofCmd = cmds[bumperId * 5 + 4];
    if (roofCmd == 1) {
        st.roofActive = false;
        st.roofElapsed = 0.0f;
    } else if (roofCmd == 0 && st.roofLastTriggerFrame != wsFrame) {
        float nextElapsed = 0.0f;
        if (bumperStyle == 0u && st.roofActive) {
            float curI = EvalBumperFlashIntensity(st.roofElapsed);
            nextElapsed = kBumperFlashAttackSec * std::clamp(curI, 0.0f, 1.0f);
        }
        st.roofActive = true;
        st.roofElapsed = nextElapsed;
        st.roofLastTriggerFrame = wsFrame;
    }
    if (st.roofActive) {
        st.roofElapsed += dt;
        if (st.roofElapsed >= kBumperFlashTotalSec) {
            st.roofActive = false;
            st.roofElapsed = 0.0f;
        }
    }

    for (int s = 0; s < 4; ++s) {
        int32_t sideCmd = cmds[bumperId * 5 + s];
        if (sideCmd == 1 && st.sideElapsed[s] < 0.14f) {
            st.sideActive[s] = false;
            st.sideElapsed[s] = 0.0f;
        } else if (sideCmd == 0 && st.sideLastTriggerFrame[s] != wsFrame) {
            st.sideActive[s] = true;
            st.sideElapsed[s] = 0.0f;
            st.sideLastTriggerFrame[s] = wsFrame;
        }
        if (st.sideActive[s]) {
            st.sideElapsed[s] += dt;
            if (st.sideElapsed[s] >= kBumperSideTotalSec) {
                st.sideActive[s] = false;
                st.sideElapsed[s] = 0.0f;
            }
        }
    }

    return &st;
}

static inline Rgb8 ShadeAndroidBumperRgb(Rgb8 base, float k, float boost) {
    auto ch = [k, boost](uint8_t c) -> uint8_t {
        float v = k * (static_cast<float>(c) + 1.0f) + k * k * boost;
        return static_cast<uint8_t>(std::clamp(static_cast<int>(std::lround(v)), 0, 255));
    };
    return {ch(base.r), ch(base.g), ch(base.b)};
}



static bool RenderAndroidBumperSide(
    const uint8_t* bumper,
    const uint8_t* roofMesh,
    int sideIdx,
    float sideElapsed,
    const CustomThemeSettings& eff
) {
    if (sideIdx != 1 && sideIdx != 2) return false;
    uint8_t* lvl      = GetLevel();
    uint8_t* renderer = GetRenderer();
    if (bumper == nullptr || roofMesh == nullptr || lvl == nullptr || renderer == nullptr) return false;
    auto* dev = *reinterpret_cast<IDirect3DDevice9* const*>(renderer + 0xcc);
    if (dev == nullptr) return false;

    float tick = std::clamp(sideElapsed * 30.0f, 0.0f, 6.0f);
    // Exact Android CGeomCube::RenderAsBumper protrusion table (0x671048):
    // states 1..6 = {-1, -3, +14, +6, +4, +2} -> ticks 0..6 = {0 -> -1 -> -3 -> +14 -> +6 -> +4 -> +2 -> 0}
    // Anchored so tick 0.0..0.5 enters -1.0, tick 1.0 = -3.0, tick 2.0 = +14.0 (push), tick 3.0 = +6.0,
    // tick 4.0 = +4.0, tick 5.0 = +2.0, tick 6.0 = 0.0 (idle).
    static constexpr float kKnotsT[8] = {0.0f, 0.35f, 1.0f, 2.0f, 3.0f, 4.0f, 5.0f, 6.0f};
    static constexpr float kKnotsD[8] = {0.0f, -1.0f, -3.0f, 14.0f, 6.0f, 4.0f, 2.0f, 0.0f};
    float d = 0.0f;
    for (int i = 0; i < 7; ++i) {
        if (tick <= kKnotsT[i + 1]) {
            float u = (tick - kKnotsT[i]) / (kKnotsT[i + 1] - kKnotsT[i]);
            d = kKnotsD[i] + (kKnotsD[i + 1] - kKnotsD[i]) * u;
            break;
        }
    }

    float litWeight = 1.0f;
    if (tick < 0.25f) {
        litWeight = SmoothStep01(tick / 0.25f);
    } else if (tick > 5.2f) {
        litWeight = 1.0f - SmoothStep01((tick - 5.2f) / 0.8f);
    }

    float cx = *reinterpret_cast<const float*>(roofMesh + 0x30);
    float cy = *reinterpret_cast<const float*>(roofMesh + 0x34);
    float cz = *reinterpret_cast<const float*>(roofMesh + 0x38);
    float sx = *reinterpret_cast<const float*>(roofMesh + 0x48);
    float sy = *reinterpret_cast<const float*>(roofMesh + 0x4c);
    float sz = *reinterpret_cast<const float*>(roofMesh + 0x50);

    float xMin0 = cx - 0.5f * sx, xMax0 = cx + 0.5f * sx;
    float yBot0 = cy - 0.5f * sy, yTop0 = cy + 0.5f * sy;
    float zMin0 = cz - 0.5f * sz, zMax0 = cz + 0.5f * sz;
    float dScaled = d * (sx / 30.0f);

    AxisPad6 sp = ComputeBumperSidePad(lvl, bumper, sideIdx);
    float xMin = xMin0 - sp.negX, xMax = xMax0 + sp.posX;
    float yBot = yBot0 - sp.negY, yTop = yTop0 + sp.posY;
    float zMin = zMin0 - sp.negZ, zMax = zMax0 + sp.posZ;

    uint8_t themeIdx = lvl[0x6c] & 3u;
    const Rgb8* pal = kAndroidLevelPalette[themeIdx];
    Rgb8 topPalCol = (sideIdx == 2) ? pal[2] : pal[4];
    Rgb8 botPalCol = (sideIdx == 2) ? pal[3] : pal[5];

    float tTop = 1.0f;
    float tBot = 0.0f;
    if (eff.wallGradient != 0u) {
        int hTiles = GetLevelHeightTiles();
        float H = (static_cast<float>(hTiles) - 0.5f) * 30.0f;
        if (H < 30.0f) H = 30.0f;
        tTop = std::clamp((yTop0 - 15.0f) / H, 0.0f, 1.0f);
        tBot = std::clamp((yBot0 - 15.0f) / H, 0.0f, 1.0f);
    } else {
        int worldY = *reinterpret_cast<const int*>(bumper + 0x10);
        float vTop = std::fmod(std::fmod(0.75f - static_cast<float>(worldY) / 120.0f, 1.0f) + 1.0f, 1.0f);
        float vBot = std::clamp(vTop + 0.25f, 0.0f, 1.0f);
        tTop = 1.0f - vTop;
        tBot = 1.0f - vBot;
    }

    Rgb8 cTop = LerpRgb8(botPalCol, topPalCol, tTop);
    Rgb8 cBot = LerpRgb8(botPalCol, topPalCol, tBot);
    Rgb8 cMid = {
        static_cast<uint8_t>((static_cast<int>(cTop.r) + static_cast<int>(cBot.r)) >> 1),
        static_cast<uint8_t>((static_cast<int>(cTop.g) + static_cast<int>(cBot.g)) >> 1),
        static_cast<uint8_t>((static_cast<int>(cTop.b) + static_cast<int>(cBot.b)) >> 1)
    };

    float px[4], py[4], pz[4];
    Rgb8  pc[4] = {cTop, cBot, cBot, cTop};
    float ax, ay, az;
    if (sideIdx == 2) {
        // Left (+Z) face: P0=(xMin,yTop,zMax), P1=(xMin,yBot,zMax), P2=(xMax,yBot,zMax), P3=(xMax,yTop,zMax)
        px[0] = xMin; py[0] = yTop; pz[0] = zMax;
        px[1] = xMin; py[1] = yBot; pz[1] = zMax;
        px[2] = xMax; py[2] = yBot; pz[2] = zMax;
        px[3] = xMax; py[3] = yTop; pz[3] = zMax;
        ax = cx; ay = cy; az = zMax + dScaled;
    } else {
        // Right (+X) face: P0=(xMax,yTop,zMax), P1=(xMax,yBot,zMax), P2=(xMax,yBot,zMin), P3=(xMax,yTop,zMin)
        px[0] = xMax; py[0] = yTop; pz[0] = zMax;
        px[1] = xMax; py[1] = yBot; pz[1] = zMax;
        px[2] = xMax; py[2] = yBot; pz[2] = zMin;
        px[3] = xMax; py[3] = yTop; pz[3] = zMin;
        ax = xMax + dScaled; ay = cy; az = cz;
    }

    constexpr float kLx = 0.4327311f;
    constexpr float kLy = 0.7212185f;
    constexpr float kLz = 0.5409138f;
    float boost = (themeIdx == 1u) ? 100.0f : 60.0f;

    BumperFlashVert verts[12];
    for (int k = 0; k < 4; ++k) {
        int kn = (k + 3) & 3;
        float e1x = ax - px[k],     e1y = ay - py[k],     e1z = az - pz[k];
        float e2x = px[kn] - px[k], e2y = py[kn] - py[k], e2z = pz[kn] - pz[k];
        float nx = e1y * e2z - e1z * e2y;
        float ny = e1z * e2x - e1x * e2z;
        float nz = e1x * e2y - e1y * e2x;
        float len = std::sqrt(nx * nx + ny * ny + nz * nz);
        float invLen = (len > 1e-6f) ? (1.0f / len) : 0.0f;
        float ndotl = (std::max)(0.0f, (nx * kLx + ny * kLy + nz * kLz) * invLen);
        float shadeK = 1.0f - (1.0f - ndotl) * (1.0f - ndotl);

        auto evalCol = [&](Rgb8 base) -> D3DCOLOR {
            Rgb8 litRgb = ShadeAndroidBumperRgb(base, shadeK, boost);
            return PackArgb(0xffu, LerpRgb8(base, litRgb, litWeight));
        };

        verts[k * 3 + 0] = {px[k],  py[k],  pz[k],  evalCol(pc[k])};
        verts[k * 3 + 1] = {ax,     ay,     az,     evalCol(cMid)};
        verts[k * 3 + 2] = {px[kn], py[kn], pz[kn], evalCol(pc[kn])};
    }

    ScopedBumperFlashD3DState guard(dev, true);
    dev->DrawPrimitiveUP(D3DPT_TRIANGLELIST, 4, verts, sizeof(BumperFlashVert));
    return true;
}

struct JavaSideStepSpec {
    uint8_t topIdx, leftIdx, botIdx, rightIdx, rimIdx;
    float   depth;
    float   rimInset; // fraction of tile size (0.04 = ~1px rim on concave frames)
};

static bool RenderJavaBumperSide(
    const uint8_t* bumper,
    const uint8_t* roofMesh,
    int sideIdx,
    float elapsed,
    bool recoilOnly
) {
    if (sideIdx != 1 && sideIdx != 2) return false;
    uint8_t* lvl      = GetLevel();
    uint8_t* renderer = GetRenderer();
    if (bumper == nullptr || roofMesh == nullptr || lvl == nullptr || renderer == nullptr) return false;
    auto* dev = *reinterpret_cast<IDirect3DDevice9* const*>(renderer + 0xcc);
    if (dev == nullptr) return false;

    uint8_t themeIdx = lvl[0x6c] & 3u;
    const Rgb8* pal = kJavaBumperSprPal[themeIdx];
    const bool isLeft = (sideIdx == 2);
    const uint8_t idleIdx = isLeft ? 16u : 17u;

    // Exact facet palette indices from Java bumpers.spr:
    // Right (+X): anim 4 = f5..f11; Left (+Z): anim 5 = f12..f18
    // Facet order matches k=0..3: {top, left, bot, right, rim}
    static constexpr JavaSideStepSpec kRightSteps[7] = {
        {14, 13, 13, 13,  9, -1.5f, 0.040f}, // f5  (tick 0: concave)
        {15, 14, 13, 14,  1, -3.0f, 0.040f}, // f6  (tick 1: deep concave + roof-color rim)
        { 4,  7, 13, 12,  4, 11.6f, 0.000f}, // f7  (tick 2: peak convex)
        { 5,  8, 13, 12,  5,  9.6f, 0.000f}, // f8  (tick 3)
        { 6, 10, 13, 11,  6,  6.0f, 0.000f}, // f9  (tick 4)
        { 8, 11, 13, 11,  8,  3.0f, 0.000f}, // f10 (tick 5)
        {10, 11, 12, 11, 10,  1.5f, 0.000f}, // f11 (tick 5.5 -> idle)
    };
    static constexpr JavaSideStepSpec kLeftSteps[7] = {
        {13, 12, 12, 12,  7, -1.5f, 0.040f}, // f12 (tick 0: concave)
        {14, 13, 12, 13,  1, -3.0f, 0.040f}, // f13 (tick 1: deep concave + roof-color rim)
        { 2,  9, 12,  9,  2, 11.6f, 0.000f}, // f14 (tick 2: peak convex)
        { 3,  9, 12,  9,  3, 10.2f, 0.000f}, // f15 (tick 3)
        { 4,  9, 12,  9,  4,  6.8f, 0.000f}, // f16 (tick 4)
        { 6,  9, 11,  9,  6,  3.3f, 0.000f}, // f17 (tick 5)
        { 7,  9, 10,  9,  7,  2.0f, 0.000f}, // f18 (tick 5.5 -> idle)
    };
    const JavaSideStepSpec* steps = isLeft ? kLeftSteps : kRightSteps;
    const JavaSideStepSpec idleSpec = {idleIdx, idleIdx, idleIdx, idleIdx, idleIdx, 0.0f, 0.0f};

    Rgb8 facetCol[4];
    Rgb8 rimCol;
    float d = 0.0f;
    float rimInset = 0.0f;

    auto blendSpecs = [&](const JavaSideStepSpec& a, const JavaSideStepSpec& b, float u) {
        u = std::clamp(u, 0.0f, 1.0f);
        facetCol[0] = LerpRgb8(pal[a.topIdx],   pal[b.topIdx],   u);
        facetCol[1] = LerpRgb8(pal[a.leftIdx],  pal[b.leftIdx],  u);
        facetCol[2] = LerpRgb8(pal[a.botIdx],   pal[b.botIdx],   u);
        facetCol[3] = LerpRgb8(pal[a.rightIdx], pal[b.rightIdx], u);
        rimCol      = LerpRgb8(pal[a.rimIdx],   pal[b.rimIdx],   u);
        d           = a.depth + (b.depth - a.depth) * u;
        rimInset    = a.rimInset + (b.rimInset - a.rimInset) * u;
    };

    float tick = std::clamp(elapsed * 30.0f, 0.0f, 6.0f);
    if (recoilOnly) {
        // Java anim 0 (left) / anim 1 (right) on non-pushing visible sides:
        // ticks 0..2.5 = step0 (f5/f12), tick 3.0 = step1 (f6/f13), tick 4.2 = idle
        if (tick < 0.45f) {
            blendSpecs(idleSpec, steps[0], SmoothStep01(tick / 0.45f));
        } else if (tick < 2.25f) {
            blendSpecs(steps[0], steps[0], 0.0f);
        } else if (tick < 3.0f) {
            blendSpecs(steps[0], steps[1], SmoothStep01((tick - 2.25f) / 0.75f));
        } else if (tick < 4.3f) {
            blendSpecs(steps[1], idleSpec, SmoothStep01((tick - 3.0f) / 1.3f));
        } else {
            return false;
        }
    } else {
        // Full 7-step push: concave wind-up (0..1.65) -> crisp punch-out (1.65..2.0) -> convex settle (2.0..6.0)
        if (tick < 0.35f) {
            blendSpecs(idleSpec, steps[0], SmoothStep01(tick / 0.35f));
        } else if (tick < 1.15f) {
            blendSpecs(steps[0], steps[1], SmoothStep01((tick - 0.35f) / 0.80f));
        } else if (tick < 2.0f) {
            // Crisp snap across d=0 from concave f6/f13 into convex f7/f14
            float u = (tick - 1.15f) / 0.85f;
            d = steps[1].depth + (steps[2].depth - steps[1].depth) * SmoothStep01(u);
            const JavaSideStepSpec& src = (d < 0.0f) ? steps[1] : steps[2];
            facetCol[0] = pal[src.topIdx];
            facetCol[1] = pal[src.leftIdx];
            facetCol[2] = pal[src.botIdx];
            facetCol[3] = pal[src.rightIdx];
            rimCol      = pal[src.rimIdx];
            rimInset    = src.rimInset;
        } else if (tick < 3.0f) {
            blendSpecs(steps[2], steps[3], tick - 2.0f);
        } else if (tick < 4.0f) {
            blendSpecs(steps[3], steps[4], tick - 3.0f);
        } else if (tick < 4.9f) {
            blendSpecs(steps[4], steps[5], (tick - 4.0f) / 0.9f);
        } else if (tick < 5.5f) {
            blendSpecs(steps[5], steps[6], (tick - 4.9f) / 0.6f);
        } else {
            blendSpecs(steps[6], idleSpec, SmoothStep01((tick - 5.5f) / 0.5f));
        }
    }

    float cx = *reinterpret_cast<const float*>(roofMesh + 0x30);
    float cy = *reinterpret_cast<const float*>(roofMesh + 0x34);
    float cz = *reinterpret_cast<const float*>(roofMesh + 0x38);
    float sx = *reinterpret_cast<const float*>(roofMesh + 0x48);
    float sy = *reinterpret_cast<const float*>(roofMesh + 0x4c);
    float sz = *reinterpret_cast<const float*>(roofMesh + 0x50);

    AxisPad6 sp = ComputeBumperSidePad(lvl, bumper, sideIdx);
    float xMin = cx - 0.5f * sx - sp.negX, xMax = cx + 0.5f * sx + sp.posX;
    float yBot = cy - 0.5f * sy - sp.negY, yTop = cy + 0.5f * sy + sp.posY;
    float zMin = cz - 0.5f * sz - sp.negZ, zMax = cz + 0.5f * sz + sp.posZ;
    float dScaled = d * (sx / 30.0f);

    float px[4], py[4], pz[4];
    float qx[4], qy[4], qz[4];
    float ax, ay, az;
    float insY = rimInset * sy;
    if (isLeft) {
        float insX = rimInset * sx;
        px[0] = xMin; py[0] = yTop; pz[0] = zMax;
        px[1] = xMin; py[1] = yBot; pz[1] = zMax;
        px[2] = xMax; py[2] = yBot; pz[2] = zMax;
        px[3] = xMax; py[3] = yTop; pz[3] = zMax;
        qx[0] = xMin + insX; qy[0] = yTop - insY; qz[0] = zMax;
        qx[1] = xMin + insX; qy[1] = yBot + insY; qz[1] = zMax;
        qx[2] = xMax - insX; qy[2] = yBot + insY; qz[2] = zMax;
        qx[3] = xMax - insX; qy[3] = yTop - insY; qz[3] = zMax;
        ax = cx; ay = cy; az = zMax + dScaled;
    } else {
        float insZ = rimInset * sz;
        px[0] = xMax; py[0] = yTop; pz[0] = zMax;
        px[1] = xMax; py[1] = yBot; pz[1] = zMax;
        px[2] = xMax; py[2] = yBot; pz[2] = zMin;
        px[3] = xMax; py[3] = yTop; pz[3] = zMin;
        qx[0] = xMax; qy[0] = yTop - insY; qz[0] = zMax - insZ;
        qx[1] = xMax; qy[1] = yBot + insY; qz[1] = zMax - insZ;
        qx[2] = xMax; qy[2] = yBot + insY; qz[2] = zMin + insZ;
        qx[3] = xMax; qy[3] = yTop - insY; qz[3] = zMin + insZ;
        ax = xMax + dScaled; ay = cy; az = cz;
    }

    BumperFlashVert verts[36]; // up to 12 tris (4 interior + 8 rim)
    int vCount = 0;

    for (int k = 0; k < 4; ++k) {
        int kn = (k + 3) & 3;
        D3DCOLOR c = PackArgb(0xffu, facetCol[k]);
        verts[vCount++] = {qx[k],  qy[k],  qz[k],  c};
        verts[vCount++] = {ax,     ay,     az,     c};
        verts[vCount++] = {qx[kn], qy[kn], qz[kn], c};
    }

    if (rimInset > 1e-4f) {
        D3DCOLOR rc = PackArgb(0xffu, rimCol);
        for (int k = 0; k < 4; ++k) {
            int kn = (k + 1) & 3;
            verts[vCount++] = {px[k],  py[k],  pz[k],  rc};
            verts[vCount++] = {px[kn], py[kn], pz[kn], rc};
            verts[vCount++] = {qx[kn], qy[kn], qz[kn], rc};
            verts[vCount++] = {px[k],  py[k],  pz[k],  rc};
            verts[vCount++] = {qx[kn], qy[kn], qz[kn], rc};
            verts[vCount++] = {qx[k],  qy[k],  qz[k],  rc};
        }
    }

    ScopedBumperFlashD3DState guard(dev, true);
    dev->DrawPrimitiveUP(D3DPT_TRIANGLELIST, static_cast<UINT>(vCount / 3), verts, sizeof(BumperFlashVert));
    return true;
}

static void RenderSmoothBumperRoofFlash(const uint8_t* bumper, const BumperAnimState* st, uint8_t bumperStyle) {
    uint8_t* lvl      = GetLevel();
    uint8_t* renderer = GetRenderer();
    if (bumper == nullptr || st == nullptr || !st->roofActive || lvl == nullptr || renderer == nullptr) return;

    const uint8_t* roofMesh = *reinterpret_cast<const uint8_t* const*>(bumper + 0x74);
    if (roofMesh == nullptr) return;
    auto* dev = *reinterpret_cast<IDirect3DDevice9* const*>(renderer + 0xcc);
    if (dev == nullptr) return;

    float cx = *reinterpret_cast<const float*>(roofMesh + 0x30);
    float cy = *reinterpret_cast<const float*>(roofMesh + 0x34);
    float cz = *reinterpret_cast<const float*>(roofMesh + 0x38);
    float sx = *reinterpret_cast<const float*>(roofMesh + 0x48);
    float sy = *reinterpret_cast<const float*>(roofMesh + 0x4c);
    float sz = *reinterpret_cast<const float*>(roofMesh + 0x50);

    float halfFrac = 0.40f;
    float topY     = cy + 0.50f * sy + 0.05f;
    D3DCOLOR col   = 0;

    if (bumperStyle == 0u) {
        // PC vanilla: 80% x 80% inner rectangle (496A59AF050DB82A.eso scale 0.8), smooth darkening
        float intensity = EvalBumperFlashIntensity(st->roofElapsed);
        int alpha = std::clamp(static_cast<int>(std::lround(intensity * kBumperFlashMaxAlpha)), 0, 255);
        if (alpha <= 0) return;
        halfFrac = 0.40f;
        col = (static_cast<D3DCOLOR>(alpha) << 24);
    } else if (bumperStyle == 1u) {
        // Android 3D (CGeomCube::RenderAsBumper): full 100% x 100% top face (no border/rim),
        // darkening 0.25 (mul 0.75) on ticks 1..3, 0.50 (mul 0.50) peak at tick 4, returning to 0 by tick 5
        float tick = st->roofElapsed * 30.0f;
        float darken = 0.0f;
        if (tick <= 0.0f || tick >= 4.4f) {
            return;
        } else if (tick < 0.45f) {
            darken = 0.25f * SmoothStep01(tick / 0.45f);
        } else if (tick < 2.25f) {
            darken = 0.25f;
        } else if (tick < 3.0f) {
            darken = 0.25f + 0.25f * SmoothStep01((tick - 2.25f) / 0.75f);
        } else {
            darken = 0.50f * (1.0f - SmoothStep01((tick - 3.0f) / 1.4f));
        }
        int alpha = std::clamp(static_cast<int>(std::lround(darken * 255.0f)), 0, 255);
        if (alpha <= 0) return;
        halfFrac = 0.50f;
        topY     = cy + 0.50f * sy + 0.03f;
        col = (static_cast<D3DCOLOR>(alpha) << 24);
    } else {
        // Java J2ME (bumpers.spr frames 2 -> 3 -> 4 -> 2): 92.6% x 92.6% inner rectangle
        // (46x27 inside 50x29 = 1px isometric rim), exact pal[themeIdx] roof colors
        // (themes 1..2 darken on f3 & f4; themes 3..4 brighten on f3 then darken on f4)
        float tick = st->roofElapsed * 30.0f;
        if (tick <= 0.0f || tick >= 4.4f) return;

        uint8_t themeIdx = lvl[0x6c] & 3u;
        const Rgb8* pal = kJavaBumperSprPal[themeIdx];
        Rgb8 cBase = pal[1];
        Rgb8 cF3   = pal[4];
        Rgb8 cF4   = pal[8];
        Rgb8 target = cBase;
        float alphaF = 1.0f;
        if (tick < 0.45f) {
            float u = SmoothStep01(tick / 0.45f);
            target = cF3;
            alphaF = u;
        } else if (tick < 2.25f) {
            target = cF3;
            alphaF = 1.0f;
        } else if (tick < 3.0f) {
            float u = SmoothStep01((tick - 2.25f) / 0.75f);
            target = LerpRgb8(cF3, cF4, u);
            alphaF = 1.0f;
        } else {
            float u = SmoothStep01((tick - 3.0f) / 1.4f);
            target = cF4;
            alphaF = 1.0f - u;
        }
        int alpha = std::clamp(static_cast<int>(std::lround(alphaF * 255.0f)), 0, 255);
        if (alpha <= 0) return;
        halfFrac = 0.463f;
        topY     = cy + 0.50f * sy + 0.04f;
        col = PackArgb(static_cast<uint8_t>(alpha), target);
    }

    float halfX = halfFrac * sx;
    float halfZ = halfFrac * sz;
    float x0 = cx - halfX, x1 = cx + halfX;
    float z0 = cz - halfZ, z1 = cz + halfZ;

    BumperFlashVert verts[6] = {
        {x0, topY, z0, col},
        {x1, topY, z0, col},
        {x1, topY, z1, col},
        {x0, topY, z0, col},
        {x1, topY, z1, col},
        {x0, topY, z1, col},
    };

    ScopedBumperFlashD3DState guard(dev, false);
    dev->DrawPrimitiveUP(D3DPT_TRIANGLELIST, 2, verts, sizeof(BumperFlashVert));
}

static void __fastcall Hook_BumperRender(uint8_t* bumper) {
    using OrigFn        = void(__thiscall*)(void*);
    using SetLightingFn = void(__thiscall*)(void*, uint8_t);
    using DrawMeshFn    = void(__thiscall*)(void*, int);

    MotionBlurEntityScope mbScope(bumper, true);
    if (bumper == nullptr) {
        reinterpret_cast<OrigFn>(0x484fa0)(bumper);
        return;
    }

    const CustomThemeSettings eff = GetEffectiveTheme();
    uint8_t bumperStyle = eff.bumpers;
    uint8_t* roofMesh  = *reinterpret_cast<uint8_t**>(bumper + 0x74);
    uint8_t* flashNode = GetBumperRoofFlashNode(roofMesh);
    BumperAnimState* animSt = UpdateBumperAnimState(bumper, bumperStyle);

    uint8_t* renderer = GetRenderer();
    uint8_t* lvl      = GetLevel();
    int bx = *reinterpret_cast<const int32_t*>(bumper + 0x08);
    int bz = *reinterpret_cast<const int32_t*>(bumper + 0x0c);
    int by = *reinterpret_cast<const int32_t*>(bumper + 0x10);

    float x0 = static_cast<float>(bx), x1 = x0 + 30.0f;
    float y0 = static_cast<float>(by), y1 = y0 + 30.0f;
    float z0 = static_cast<float>(bz), z1 = z0 + 30.0f;
    if (roofMesh != nullptr) {
        float cx = *reinterpret_cast<const float*>(roofMesh + 0x30);
        float cy = *reinterpret_cast<const float*>(roofMesh + 0x34);
        float cz = *reinterpret_cast<const float*>(roofMesh + 0x38);
        float sx = std::fabs(*reinterpret_cast<const float*>(roofMesh + 0x48));
        float sy = std::fabs(*reinterpret_cast<const float*>(roofMesh + 0x4c));
        float sz = std::fabs(*reinterpret_cast<const float*>(roofMesh + 0x50));
        if (sx >= 1.0f && sy >= 1.0f && sz >= 1.0f) {
            x0 = cx - 0.5f * sx; x1 = cx + 0.5f * sx;
            y0 = cy - 0.5f * sy; y1 = cy + 0.5f * sy;
            z0 = cz - 0.5f * sz; z1 = cz + 0.5f * sz;
        }
    }

    ScopedThemeLight lightGuard;
    if (bumperStyle == 0u && eff.playerCube != 0u) {
        lightGuard.BeginRestorePc();
    }

    // Only flush tcache[0] when WALL_TARGET_BUMPER can resolve a different D3D9 texture than WALL_TARGET_TERRAIN.
    const bool needBumperTexFlush = (bumperStyle != eff.terrain) || (bumperStyle == 2u) || IsGraphicsPreviewActive();
    if (needBumperTexFlush) {
        OnColorThemeChanged();
    }
    g_wallDrawTarget = WALL_TARGET_BUMPER;

    {
        ScopedDepthBias bumperDepthGuard(GetD3DDevice(), kBumperDepthBias);

        for (int i = 0; i < 4; ++i) {
            uint8_t* sideMesh = *reinterpret_cast<uint8_t**>(bumper + 0x54 + i * 8);
            if (sideMesh == nullptr) continue;

            bool customSideDrawn = false;
            if (bumperStyle != 0u && animSt != nullptr && roofMesh != nullptr && (i == 1 || i == 2)) {
                if (bumperStyle == 1u && animSt->sideActive[i]) {
                    customSideDrawn = RenderAndroidBumperSide(bumper, roofMesh, i, animSt->sideElapsed[i], eff);
                } else if (bumperStyle == 2u) {
                    if (animSt->sideActive[i]) {
                        customSideDrawn = RenderJavaBumperSide(bumper, roofMesh, i, animSt->sideElapsed[i], false);
                    } else if (animSt->roofActive && animSt->roofElapsed * 30.0f < 4.3f) {
                        customSideDrawn = RenderJavaBumperSide(bumper, roofMesh, i, animSt->roofElapsed, true);
                    }
                }
            }

            if (!customSideDrawn) {
                ScopedWorldBoxPad sidePad;
                sidePad.Begin(x0, x1, y0, y1, z0, z1, ComputeBumperSidePad(lvl, bumper, i));
                uint8_t savedLight = (renderer != nullptr) ? renderer[0x03] : 1u;
                if (renderer != nullptr) {
                    uint8_t wantLight = 0u;
                    if (bumperStyle == 0u
                        && *reinterpret_cast<const uint32_t*>(sideMesh + 0x1c) != 5u
                        && *reinterpret_cast<const uint32_t*>(sideMesh + 0x08) != 0u) {
                        wantLight = 1u;
                    }
                    reinterpret_cast<SetLightingFn>(0x405e40)(renderer, wantLight);
                }
                Hook_SetHeightUV(sideMesh, by);
                reinterpret_cast<DrawMeshFn>(0x421460)(sideMesh, 0);
                if (bumperStyle == 0u && renderer != nullptr) {
                    reinterpret_cast<SetLightingFn>(0x405e40)(renderer, savedLight);
                }
            }
        }

        if (roofMesh != nullptr) {
            ScopedWorldBoxPad roofPad;
            roofPad.Begin(x0, x1, y0, y1, z0, z1, ComputeBumperRoofPad(lvl, bumper));
            if (bumperStyle != 0u && renderer != nullptr) {
                reinterpret_cast<SetLightingFn>(0x405e40)(renderer, 0);
            }
            Hook_SetHeightUV(roofMesh, by);
            uint8_t savedVis = 0;
            if (flashNode != nullptr) {
                savedVis = flashNode[0x1a1];
                flashNode[0x1a1] = 0;
            }
            reinterpret_cast<DrawMeshFn>(0x421460)(roofMesh, 0);
            if (flashNode != nullptr) {
                flashNode[0x1a1] = savedVis;
            }
        }
    }

    g_wallDrawTarget = WALL_TARGET_TERRAIN;
    if (needBumperTexFlush) {
        OnColorThemeChanged();
    }

    if (bumperStyle != 0u && renderer != nullptr) {
        reinterpret_cast<SetLightingFn>(0x405e40)(renderer, 1);
    }

    RenderSmoothBumperRoofFlash(bumper, animSt, bumperStyle);
}


void ResetThemeBumperCaches() {
    g_bumperAnimStates.clear();
    g_bumperFlashLevel = nullptr;
    g_bumperFlashLastWsFrame = 0;
}

} // namespace edgemod

void RegisterColorThemeBumpers() {
    using namespace edgemod;

    // 3. WorldScreen::render Bumper::render (0x47b269, 5B)
    static const uint8_t exBumperRender[5] = {0xe8, 0x32, 0x9d, 0x00, 0x00};
    RegRelCall(0x47b269, exBumperRender, 5, 5, &Hook_BumperRender);

}
