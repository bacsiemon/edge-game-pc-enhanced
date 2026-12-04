#pragma once

#include "config/mod_state.h"
#include "menus/smooth/smooth_shared.h"
#include <d3d9.h>
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace edgemod {

struct Rgb8 {
    uint8_t r;
    uint8_t g;
    uint8_t b;
};

constexpr uint32_t kTexturesFolderHash = 0x039573F7u;
constexpr uint32_t kRainbowCubeHash    = 0x7D4C829Bu;
constexpr uint32_t kFlickeringStarHash = 0xDBC9C60Au;

constexpr uint32_t kPcSwitchLeftVCol       = 0xff8b95aau;
constexpr uint32_t kPcSwitchRightVCol      = 0xff858fa2u;
constexpr uint32_t kAndroidSwitchLeftVCol  = 0xffd6dfeau;
constexpr uint32_t kAndroidSwitchRightVCol = 0xffbec3cbu;
constexpr uint32_t kJavaSwitchLeftVCol     = 0xffd3e1e9u;
constexpr uint32_t kJavaSwitchRightVCol    = 0xff849dadu;

enum WallDrawTarget : uint8_t {
    WALL_TARGET_TERRAIN     = 0,
    WALL_TARGET_MOVING_PLAT = 1,
    WALL_TARGET_BUMPER      = 2
};

inline uint32_t PackArgb(uint8_t a, Rgb8 c) {
    return (static_cast<uint32_t>(a) << 24)
         | (static_cast<uint32_t>(c.r) << 16)
         | (static_cast<uint32_t>(c.g) << 8)
         | static_cast<uint32_t>(c.b);
}

inline Rgb8 LerpRgb8(Rgb8 a, Rgb8 b, float t) {
    if (t <= 0.0f) return a;
    if (t >= 1.0f) return b;
    auto ch = [t](uint8_t x, uint8_t y) -> uint8_t {
        int v = static_cast<int>(std::lround(static_cast<float>(x) + static_cast<float>(y - x) * t));
        return static_cast<uint8_t>(std::clamp(v, 0, 255));
    };
    return {ch(a.r, b.r), ch(a.g, b.g), ch(a.b, b.b)};
}

inline bool IsLevelWallHash(uint32_t hash0) {
    return hash0 == 0xFBC6CF7Bu || hash0 == 0x6224A97Au
        || hash0 == 0xA3AA76BAu || hash0 == 0x8A916339u;
}

inline IDirect3DDevice9* GetThemeD3DDevice() {
    return reinterpret_cast<IDirect3DDevice9*(__cdecl*)()>(0x40e6c0)();
}

// Shared palette tables (defined in theme_core.cpp)
extern const Rgb8 kAndroidLevelPalette[4][11];
extern const Rgb8 kAndroidPlatEdgePalette[4][9][3];
extern const Rgb8 kJavaBumperSprPal[4][18];

// Shared render state (defined in theme_core.cpp)
extern IDirect3DDevice9* g_cachedDev;
extern bool              g_inSkyboxStarRender;
extern int               g_mobileFallingBucket;
extern WallDrawTarget    g_wallDrawTarget;
extern bool              g_inMovingPlatEdgeRender;
extern bool              g_inHoloSwitchRender;
extern bool              g_prismMatOverride;
extern int               g_javaCubeDeltaTopRight[3];
extern uint32_t          g_rawCubePal15;

// Shared lighting helper (methods defined in theme_core.cpp)
struct ScopedThemeLight {
    IDirect3DDevice9* dev = nullptr;
    D3DLIGHT9 saved0{};
    D3DLIGHT9 saved1{};
    BOOL saved1En = FALSE;
    bool hasSaved0 = false;
    bool hasSaved1 = false;

    void BeginRestorePc();
    void BeginSingle(D3DCOLORVALUE diffuse, D3DVECTOR dir);
    void BeginWorldStyle(uint8_t style);
    ~ScopedThemeLight();
};

// Cross-submodule helpers
IDirect3DTexture9* GetPreviewPlanetD3DTex(IDirect3DDevice9* dev, uint8_t themeIdx, uint8_t planetStyle);
void               ReleaseCachedTexturesOnDeviceChange(IDirect3DDevice9* d3dDev);
void __cdecl       Hook_ComputeCubePalette(int theme);
int                GetLevelHeightTiles();
void __cdecl       Hook_SetHeightUV(void* model, int y);
void               ReleaseWallSubMeshBuffers();
constexpr float   kPlatformDepthBiasStep    = 1.5e-6f;
constexpr float   kFallingPlatformDepthBias = 0.75e-6f;
constexpr float   kBumperDepthBias          = -0.75e-6f;
constexpr uint8_t kMaxOverlapLayer          = 6u;
constexpr float   kCutoutSeamPad            = 0.12f;

struct ScopedDepthBias {
    IDirect3DDevice9* dev = nullptr;
    DWORD savedBias = 0;
    bool active = false;

    ScopedDepthBias(IDirect3DDevice9* d, float bias) : dev(d) {
        if (dev != nullptr && bias != 0.0f) {
            dev->GetRenderState(D3DRS_DEPTHBIAS, &savedBias);
            DWORD dwBias = 0;
            std::memcpy(&dwBias, &bias, sizeof(dwBias));
            dev->SetRenderState(D3DRS_DEPTHBIAS, dwBias);
            active = true;
        }
    }

    ~ScopedDepthBias() {
        if (active && dev != nullptr) {
            dev->SetRenderState(D3DRS_DEPTHBIAS, savedBias);
        }
    }
};

struct AxisPad6 {
    float negX = 0.0f, posX = 0.0f;
    float negY = 0.0f, posY = 0.0f;
    float negZ = 0.0f, posZ = 0.0f;
};

struct ScopedWorldBoxPad {
    void* ms = nullptr;
    bool  active = false;

    ScopedWorldBoxPad() = default;
    ~ScopedWorldBoxPad() { End(); }
    ScopedWorldBoxPad(const ScopedWorldBoxPad&) = delete;
    ScopedWorldBoxPad& operator=(const ScopedWorldBoxPad&) = delete;

    void Begin(
        float x0, float x1, float y0, float y1, float z0, float z1,
        const AxisPad6& p
    ) {
        if (active) End();
        if (p.negX == 0.0f && p.posX == 0.0f
            && p.negY == 0.0f && p.posY == 0.0f
            && p.negZ == 0.0f && p.posZ == 0.0f) {
            return;
        }
        float wx = x1 - x0;
        float wy = y1 - y0;
        float wz = z1 - z0;
        if (wx < 1.0f || wy < 1.0f || wz < 1.0f) return;

        void* stack = *reinterpret_cast<void* const*>(0x5f87d0);
        if (stack == nullptr) return;

        float sx = (wx + p.negX + p.posX) / wx;
        float sy = (wy + p.negY + p.posY) / wy;
        float sz = (wz + p.negZ + p.posZ) / wz;
        float tx = (x0 - p.negX) - x0 * sx;
        float ty = (y0 - p.negY) - y0 * sy;
        float tz = (z0 - p.negZ) - z0 * sz;

        float mat[16] = {
            sx,   0.0f, 0.0f, 0.0f,
            0.0f, sy,   0.0f, 0.0f,
            0.0f, 0.0f, sz,   0.0f,
            tx,   ty,   tz,   1.0f,
        };
        reinterpret_cast<void(__thiscall*)(void*)>(0x41f750)(stack);
        reinterpret_cast<void(__thiscall*)(void*, const float*)>(0x41f520)(stack, mat);
        ms = stack;
        active = true;
    }

    void End() {
        if (!active || ms == nullptr) return;
        reinterpret_cast<void(__thiscall*)(void*)>(0x41f610)(ms);
        ms = nullptr;
        active = false;
    }
};

struct BumperFlashVert {
    float x, y, z;
    D3DCOLOR color;
};
constexpr DWORD kBumperFlashFvf = D3DFVF_XYZ | D3DFVF_DIFFUSE;

struct ScopedBumperFlashD3DState {
    IDirect3DDevice9* dev = nullptr;
    D3DMATRIX savedWorld{};
    DWORD rsLighting = 0, rsCull = 0, rsZEnable = 0, rsZWrite = 0;
    DWORD rsAlphaBlend = 0, rsSrcBlend = 0, rsDstBlend = 0, rsAlphaTest = 0;
    DWORD rsFog = 0, rsSpecular = 0, rsColorVert = 0, rsDiffuseSrc = 0, rsShadeMode = 0;
    DWORD tss0ColorOp = 0, tss0ColorArg1 = 0, tss0AlphaOp = 0, tss0AlphaArg1 = 0;
    DWORD tss1ColorOp = 0, tss1AlphaOp = 0;
    DWORD savedFvf = 0;
    IDirect3DBaseTexture9* savedTex0 = nullptr;
    IDirect3DVertexShader9* savedVs = nullptr;
    IDirect3DPixelShader9* savedPs = nullptr;
    bool valid = false;

    explicit ScopedBumperFlashD3DState(IDirect3DDevice9* d, bool opaqueWriteZ = false) : dev(d) {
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
        dev->GetTextureStageState(0, D3DTSS_COLOROP, &tss0ColorOp);
        dev->GetTextureStageState(0, D3DTSS_COLORARG1, &tss0ColorArg1);
        dev->GetTextureStageState(0, D3DTSS_ALPHAOP, &tss0AlphaOp);
        dev->GetTextureStageState(0, D3DTSS_ALPHAARG1, &tss0AlphaArg1);
        dev->GetTextureStageState(1, D3DTSS_COLOROP, &tss1ColorOp);
        dev->GetTextureStageState(1, D3DTSS_ALPHAOP, &tss1AlphaOp);
        dev->GetFVF(&savedFvf);
        dev->GetTexture(0, &savedTex0);
        dev->GetVertexShader(&savedVs);
        dev->GetPixelShader(&savedPs);
        valid = true;

        D3DMATRIX ident{};
        ident._11 = ident._22 = ident._33 = ident._44 = 1.0f;
        dev->SetTransform(D3DTS_WORLD, &ident);
        dev->SetVertexShader(nullptr);
        dev->SetPixelShader(nullptr);
        dev->SetTexture(0, nullptr);
        dev->SetFVF(kBumperFlashFvf);
        dev->SetRenderState(D3DRS_LIGHTING, FALSE);
        dev->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE);
        dev->SetRenderState(D3DRS_ZENABLE, TRUE);
        dev->SetRenderState(D3DRS_ZWRITEENABLE, opaqueWriteZ ? TRUE : FALSE);
        dev->SetRenderState(D3DRS_ALPHABLENDENABLE, opaqueWriteZ ? FALSE : TRUE);
        dev->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_SRCALPHA);
        dev->SetRenderState(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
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

    ~ScopedBumperFlashD3DState() {
        if (!valid || dev == nullptr) return;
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
        dev->SetTextureStageState(0, D3DTSS_COLOROP, tss0ColorOp);
        dev->SetTextureStageState(0, D3DTSS_COLORARG1, tss0ColorArg1);
        dev->SetTextureStageState(0, D3DTSS_ALPHAOP, tss0AlphaOp);
        dev->SetTextureStageState(0, D3DTSS_ALPHAARG1, tss0AlphaArg1);
        dev->SetTextureStageState(1, D3DTSS_COLOROP, tss1ColorOp);
        dev->SetTextureStageState(1, D3DTSS_ALPHAOP, tss1AlphaOp);
        dev->SetFVF(savedFvf);
        dev->SetTexture(0, savedTex0);
        if (savedTex0 != nullptr) savedTex0->Release();
        dev->SetVertexShader(savedVs);
        if (savedVs != nullptr) savedVs->Release();
        dev->SetPixelShader(savedPs);
        if (savedPs != nullptr) savedPs->Release();

        uint32_t* tcache = *reinterpret_cast<uint32_t**>(0x5f87cc);
        if (tcache != nullptr) *tcache = 0;
    }
};

AxisPad6           ComputeBumperSidePad(const uint8_t* lvl, const uint8_t* bumper, int sideIdx);
AxisPad6           ComputeBumperRoofPad(const uint8_t* lvl, const uint8_t* bumper);
void               BeginParkedMovingPlatPad(ScopedWorldBoxPad& pad, const uint8_t* plat, int32_t state);
void               ResetThemeBumperCaches();
void               ResetThemeEntityCaches();

} // namespace edgemod
