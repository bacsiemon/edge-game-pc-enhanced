#include "config/mod_state.h"
#include "shaders/edge_timer_shaders.h"
#include <d3d9.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

namespace {

using namespace edgemod;

struct TimerVert3D {
    float    x, y, z;
    D3DCOLOR diffuse;
};
constexpr DWORD kTimer3DFvf = D3DFVF_XYZ | D3DFVF_DIFFUSE;

struct TimerVert3DAA {
    float    x, y, z;
    D3DCOLOR diffuse;
    float    u, v;
    float    atlasX, gw, gh;
};

struct TimerVert2D {
    float    x, y, z, rhw;
    D3DCOLOR diffuse;
};
constexpr DWORD kTimer2DFvf = D3DFVF_XYZRHW | D3DFVF_DIFFUSE;

struct GlyphRect {
    uint8_t x, y, w, h;
};

// Matches PC 0x586400/0x5f3ac0 and Android 0x670669/0x670674 pixel-for-pixel
static const uint8_t kGlyphRectCounts[11] = {
    4, 2, 5, 4, 3, 5, 5, 2, 5, 5, 3
};

static const GlyphRect kGlyphRects[11][5] = {
    {{0, 0, 3, 1}, {0, 1, 1, 3}, {2, 1, 1, 3}, {0, 4, 3, 1}, {0, 0, 0, 0}}, // 0
    {{1, 0, 1, 1}, {2, 0, 1, 5}, {0, 0, 0, 0}, {0, 0, 0, 0}, {0, 0, 0, 0}}, // 1
    {{0, 0, 2, 1}, {2, 0, 1, 3}, {0, 2, 2, 1}, {0, 3, 1, 2}, {1, 4, 2, 1}}, // 2
    {{0, 0, 2, 1}, {2, 0, 1, 5}, {1, 2, 1, 1}, {0, 4, 2, 1}, {0, 0, 0, 0}}, // 3
    {{0, 0, 1, 3}, {1, 2, 1, 1}, {2, 0, 1, 5}, {0, 0, 0, 0}, {0, 0, 0, 0}}, // 4
    {{0, 0, 3, 1}, {0, 1, 1, 1}, {0, 2, 3, 1}, {2, 3, 1, 1}, {0, 4, 3, 1}}, // 5
    {{0, 0, 1, 5}, {1, 0, 2, 1}, {1, 2, 2, 1}, {2, 3, 1, 1}, {1, 4, 2, 1}}, // 6
    {{0, 0, 3, 1}, {2, 1, 1, 4}, {0, 0, 0, 0}, {0, 0, 0, 0}, {0, 0, 0, 0}}, // 7
    {{0, 0, 1, 5}, {2, 0, 1, 5}, {1, 0, 1, 1}, {1, 2, 1, 1}, {1, 4, 1, 1}}, // 8
    {{0, 0, 1, 3}, {2, 0, 1, 5}, {1, 0, 1, 1}, {1, 2, 1, 1}, {0, 4, 2, 1}}, // 9
    {{0, 0, 1, 6}, {1, 0, 1, 5}, {2, 0, 1, 4}, {0, 0, 0, 0}, {0, 0, 0, 0}}, // 10 (prime ')
};

struct Edge3DSlotState {
    bool    active  = false;
    uint8_t dirCode = 2;
    float   smoothX = 0.0f;
    float   smoothY = 0.0f;
    float   smoothZ = 0.0f;
};

Edge3DSlotState g_slotState[2]{};

template <typename T>
static void SafeReleaseEt(T*& ptr) {
    if (ptr != nullptr) {
        ptr->Release();
        ptr = nullptr;
    }
}

struct EdgeTimer3DResources {
    IDirect3DDevice9*            dev        = nullptr;
    IDirect3DTexture9*           glyphTex   = nullptr;
    IDirect3DVertexDeclaration9* vertDecl   = nullptr;
    IDirect3DVertexShader9*      vs         = nullptr;
    IDirect3DPixelShader9*       ps         = nullptr;
    bool                         initFailed = false;

    void ReleaseAll() {
        SafeReleaseEt(ps);
        SafeReleaseEt(vs);
        SafeReleaseEt(vertDecl);
        SafeReleaseEt(glyphTex);
        dev = nullptr;
        initFailed = false;
    }
};

EdgeTimer3DResources s_etRes{};

static D3DMATRIX MulMat4Et(const D3DMATRIX& a, const D3DMATRIX& b) {
    D3DMATRIX r{};
    for (int i = 0; i < 4; ++i) {
        for (int j = 0; j < 4; ++j) {
            r.m[i][j] =
                a.m[i][0] * b.m[0][j] +
                a.m[i][1] * b.m[1][j] +
                a.m[i][2] * b.m[2][j] +
                a.m[i][3] * b.m[3][j];
        }
    }
    return r;
}

static bool EnsureEdgeTimer3DResources(IDirect3DDevice9* dev) {
    if (dev == nullptr) return false;
    if (s_etRes.dev == dev) {
        return !s_etRes.initFailed;
    }

    s_etRes.ReleaseAll();
    s_etRes.dev = dev;

    IDirect3D9* d3d9 = nullptr;
    if (FAILED(dev->GetDirect3D(&d3d9)) || d3d9 == nullptr) {
        s_etRes.initFailed = true;
        return false;
    }

    D3DCAPS9 caps{};
    D3DDEVICE_CREATION_PARAMETERS cp{};
    HRESULT hrCp = dev->GetCreationParameters(&cp);
    UINT adapter = SUCCEEDED(hrCp) ? cp.AdapterOrdinal : 0u;
    D3DDEVTYPE devType = SUCCEEDED(hrCp) ? cp.DeviceType : D3DDEVTYPE_HAL;
    HRESULT hrCaps = d3d9->GetDeviceCaps(adapter, devType, &caps);
    d3d9->Release();

    bool sm3Ok = SUCCEEDED(hrCaps) &&
                 caps.VertexShaderVersion >= D3DVS_VERSION(3, 0) &&
                 caps.PixelShaderVersion >= D3DPS_VERSION(3, 0);
    if (!sm3Ok) {
        s_etRes.initFailed = true;
        return false;
    }

    auto failInit = [&]() {
        s_etRes.ReleaseAll();
        s_etRes.dev = dev;
        s_etRes.initFailed = true;
        return false;
    };

    if (FAILED(dev->CreateTexture(64u, 8u, 1u, 0u, D3DFMT_A8R8G8B8, D3DPOOL_MANAGED, &s_etRes.glyphTex, nullptr)) ||
        s_etRes.glyphTex == nullptr) {
        return failInit();
    }

    D3DLOCKED_RECT lr{};
    if (FAILED(s_etRes.glyphTex->LockRect(0u, &lr, nullptr, 0u)) || lr.pBits == nullptr) {
        return failInit();
    }
    uint8_t* base = static_cast<uint8_t*>(lr.pBits);
    for (int y = 0; y < 8; ++y) {
        std::memset(base + y * lr.Pitch, 0, 64u * 4u);
    }
    auto setTexel = [&](int x, int y) {
        if (x >= 0 && x < 64 && y >= 0 && y < 8) {
            reinterpret_cast<uint32_t*>(base + y * lr.Pitch)[x] = 0xFFFFFFFFu;
        }
    };
    for (int g = 0; g <= 10; ++g) {
        int cnt = kGlyphRectCounts[g];
        for (int i = 0; i < cnt; ++i) {
            const GlyphRect& r = kGlyphRects[g][i];
            for (int dy = 0; dy < r.h; ++dy) {
                for (int dx = 0; dx < r.w; ++dx) {
                    setTexel(g * 4 + r.x + dx, r.y + dy);
                }
            }
        }
    }
    // Glyph 11: decimal dot '.' (1x1 cell)
    setTexel(11 * 4, 0);
    s_etRes.glyphTex->UnlockRect(0u);

    static const D3DVERTEXELEMENT9 kVertElements[] = {
        {0,  0, D3DDECLTYPE_FLOAT3,   D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_POSITION, 0},
        {0, 12, D3DDECLTYPE_D3DCOLOR, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_COLOR,    0},
        {0, 16, D3DDECLTYPE_FLOAT2,   D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_TEXCOORD, 0},
        {0, 24, D3DDECLTYPE_FLOAT3,   D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_TEXCOORD, 1},
        D3DDECL_END()
    };
    if (FAILED(dev->CreateVertexDeclaration(kVertElements, &s_etRes.vertDecl)) ||
        FAILED(dev->CreateVertexShader(reinterpret_cast<const DWORD*>(shaders::kVsEdgeTimer3D), &s_etRes.vs)) ||
        FAILED(dev->CreatePixelShader(reinterpret_cast<const DWORD*>(shaders::kPsEdgeTimer3D), &s_etRes.ps))) {
        return failInit();
    }

    return true;
}

static void ResetEdge3DState() {
    g_slotState[0].active = false;
    g_slotState[1].active = false;
}

struct ScopedEdgeTimer2DD3DState {
    IDirect3DDevice9* dev = nullptr;
    DWORD rsLighting = 0, rsCull = 0, rsZEnable = 0, rsZWrite = 0;
    DWORD rsAlphaBlend = 0, rsSrcBlend = 0, rsDstBlend = 0, rsAlphaTest = 0;
    DWORD rsFog = 0, rsColorVert = 0, rsDiffuseSrc = 0;
    DWORD tss0ColorOp = 0, tss0ColorArg1 = 0, tss0AlphaOp = 0, tss0AlphaArg1 = 0;
    DWORD tss1ColorOp = 0, tss1AlphaOp = 0;
    DWORD savedFvf = 0;
    IDirect3DVertexDeclaration9* savedDecl = nullptr;
    IDirect3DBaseTexture9* savedTex0 = nullptr;
    IDirect3DPixelShader9* savedPs = nullptr;
    bool valid = false;

    explicit ScopedEdgeTimer2DD3DState(IDirect3DDevice9* d) : dev(d) {
        if (dev == nullptr) return;
        dev->GetRenderState(D3DRS_LIGHTING, &rsLighting);
        dev->GetRenderState(D3DRS_CULLMODE, &rsCull);
        dev->GetRenderState(D3DRS_ZENABLE, &rsZEnable);
        dev->GetRenderState(D3DRS_ZWRITEENABLE, &rsZWrite);
        dev->GetRenderState(D3DRS_ALPHABLENDENABLE, &rsAlphaBlend);
        dev->GetRenderState(D3DRS_SRCBLEND, &rsSrcBlend);
        dev->GetRenderState(D3DRS_DESTBLEND, &rsDstBlend);
        dev->GetRenderState(D3DRS_ALPHATESTENABLE, &rsAlphaTest);
        dev->GetRenderState(D3DRS_FOGENABLE, &rsFog);
        dev->GetRenderState(D3DRS_COLORVERTEX, &rsColorVert);
        dev->GetRenderState(D3DRS_DIFFUSEMATERIALSOURCE, &rsDiffuseSrc);
        dev->GetTextureStageState(0, D3DTSS_COLOROP, &tss0ColorOp);
        dev->GetTextureStageState(0, D3DTSS_COLORARG1, &tss0ColorArg1);
        dev->GetTextureStageState(0, D3DTSS_ALPHAOP, &tss0AlphaOp);
        dev->GetTextureStageState(0, D3DTSS_ALPHAARG1, &tss0AlphaArg1);
        dev->GetTextureStageState(1, D3DTSS_COLOROP, &tss1ColorOp);
        dev->GetTextureStageState(1, D3DTSS_ALPHAOP, &tss1AlphaOp);
        dev->GetFVF(&savedFvf);
        if (savedFvf == 0) {
            dev->GetVertexDeclaration(&savedDecl);
        }
        dev->GetTexture(0, &savedTex0);
        dev->GetPixelShader(&savedPs);
        valid = true;

        if (savedPs != nullptr) dev->SetPixelShader(nullptr);
        if (savedTex0 != nullptr) dev->SetTexture(0, nullptr);
        dev->SetFVF(kTimer2DFvf);
        dev->SetRenderState(D3DRS_LIGHTING, FALSE);
        dev->SetRenderState(D3DRS_FOGENABLE, FALSE);
        dev->SetRenderState(D3DRS_ALPHATESTENABLE, FALSE);
        dev->SetRenderState(D3DRS_COLORVERTEX, TRUE);
        dev->SetRenderState(D3DRS_DIFFUSEMATERIALSOURCE, D3DMCS_COLOR1);
        dev->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE);
        dev->SetRenderState(D3DRS_ZENABLE, FALSE);
        dev->SetRenderState(D3DRS_ZWRITEENABLE, FALSE);
        dev->SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);
        dev->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_SRCALPHA);
        dev->SetRenderState(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
        dev->SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_SELECTARG1);
        dev->SetTextureStageState(0, D3DTSS_COLORARG1, D3DTA_DIFFUSE);
        dev->SetTextureStageState(0, D3DTSS_ALPHAOP, D3DTOP_SELECTARG1);
        dev->SetTextureStageState(0, D3DTSS_ALPHAARG1, D3DTA_DIFFUSE);
        dev->SetTextureStageState(1, D3DTSS_COLOROP, D3DTOP_DISABLE);
        dev->SetTextureStageState(1, D3DTSS_ALPHAOP, D3DTOP_DISABLE);
    }

    ~ScopedEdgeTimer2DD3DState() {
        if (!valid || dev == nullptr) return;
        dev->SetRenderState(D3DRS_LIGHTING, rsLighting);
        dev->SetRenderState(D3DRS_CULLMODE, rsCull);
        dev->SetRenderState(D3DRS_ZENABLE, rsZEnable);
        dev->SetRenderState(D3DRS_ZWRITEENABLE, rsZWrite);
        dev->SetRenderState(D3DRS_ALPHABLENDENABLE, rsAlphaBlend);
        dev->SetRenderState(D3DRS_SRCBLEND, rsSrcBlend);
        dev->SetRenderState(D3DRS_DESTBLEND, rsDstBlend);
        dev->SetRenderState(D3DRS_ALPHATESTENABLE, rsAlphaTest);
        dev->SetRenderState(D3DRS_FOGENABLE, rsFog);
        dev->SetRenderState(D3DRS_COLORVERTEX, rsColorVert);
        dev->SetRenderState(D3DRS_DIFFUSEMATERIALSOURCE, rsDiffuseSrc);
        dev->SetTextureStageState(0, D3DTSS_COLOROP, tss0ColorOp);
        dev->SetTextureStageState(0, D3DTSS_COLORARG1, tss0ColorArg1);
        dev->SetTextureStageState(0, D3DTSS_ALPHAOP, tss0AlphaOp);
        dev->SetTextureStageState(0, D3DTSS_ALPHAARG1, tss0AlphaArg1);
        dev->SetTextureStageState(1, D3DTSS_COLOROP, tss1ColorOp);
        dev->SetTextureStageState(1, D3DTSS_ALPHAOP, tss1AlphaOp);
        if (savedFvf != 0) {
            dev->SetFVF(savedFvf);
        } else if (savedDecl != nullptr) {
            dev->SetVertexDeclaration(savedDecl);
        }
        if (savedDecl != nullptr) savedDecl->Release();
        if (savedTex0 != nullptr) {
            dev->SetTexture(0, savedTex0);
            savedTex0->Release();
        }
        if (savedPs != nullptr) {
            dev->SetPixelShader(savedPs);
            savedPs->Release();
        }

        uint32_t* tcache = *reinterpret_cast<uint32_t**>(0x5f87cc);
        if (tcache != nullptr) *tcache = 0;
    }
};

struct ScopedEdgeTimer3DD3DState {
    IDirect3DDevice9* dev = nullptr;
    D3DMATRIX savedWorld{};
    DWORD rsLighting = 0, rsCull = 0, rsZEnable = 0, rsZWrite = 0;
    DWORD rsAlphaBlend = 0, rsSrcBlend = 0, rsDstBlend = 0, rsAlphaTest = 0;
    DWORD rsFog = 0, rsSpecular = 0, rsColorVert = 0, rsDiffuseSrc = 0, rsShadeMode = 0;
    DWORD tss0ColorOp = 0, tss0ColorArg1 = 0, tss0AlphaOp = 0, tss0AlphaArg1 = 0;
    DWORD tss1ColorOp = 0, tss1AlphaOp = 0;
    DWORD samp0Min = 0, samp0Mag = 0, samp0Mip = 0, samp0AddrU = 0, samp0AddrV = 0, samp0Srgb = 0;
    DWORD savedFvf = 0;
    IDirect3DVertexDeclaration9* savedDecl = nullptr;
    IDirect3DBaseTexture9* savedTex0 = nullptr;
    IDirect3DVertexShader9* savedVs = nullptr;
    IDirect3DPixelShader9* savedPs = nullptr;
    bool valid = false;

    explicit ScopedEdgeTimer3DD3DState(IDirect3DDevice9* d) : dev(d) {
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
        dev->GetSamplerState(0, D3DSAMP_MINFILTER, &samp0Min);
        dev->GetSamplerState(0, D3DSAMP_MAGFILTER, &samp0Mag);
        dev->GetSamplerState(0, D3DSAMP_MIPFILTER, &samp0Mip);
        dev->GetSamplerState(0, D3DSAMP_ADDRESSU, &samp0AddrU);
        dev->GetSamplerState(0, D3DSAMP_ADDRESSV, &samp0AddrV);
        dev->GetSamplerState(0, D3DSAMP_SRGBTEXTURE, &samp0Srgb);
        dev->GetFVF(&savedFvf);
        dev->GetVertexDeclaration(&savedDecl);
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
        dev->SetFVF(kTimer3DFvf);
        dev->SetRenderState(D3DRS_LIGHTING, FALSE);
        dev->SetRenderState(D3DRS_FOGENABLE, FALSE);
        dev->SetRenderState(D3DRS_SPECULARENABLE, FALSE);
        dev->SetRenderState(D3DRS_ALPHATESTENABLE, FALSE);
        dev->SetRenderState(D3DRS_COLORVERTEX, TRUE);
        dev->SetRenderState(D3DRS_DIFFUSEMATERIALSOURCE, D3DMCS_COLOR1);
        dev->SetRenderState(D3DRS_SHADEMODE, D3DSHADE_GOURAUD);
        dev->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE);
        dev->SetRenderState(D3DRS_ZENABLE, FALSE);
        dev->SetRenderState(D3DRS_ZWRITEENABLE, FALSE);
        dev->SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);
        dev->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_SRCALPHA);
        dev->SetRenderState(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
        dev->SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_SELECTARG1);
        dev->SetTextureStageState(0, D3DTSS_COLORARG1, D3DTA_DIFFUSE);
        dev->SetTextureStageState(0, D3DTSS_ALPHAOP, D3DTOP_SELECTARG1);
        dev->SetTextureStageState(0, D3DTSS_ALPHAARG1, D3DTA_DIFFUSE);
        dev->SetTextureStageState(1, D3DTSS_COLOROP, D3DTOP_DISABLE);
        dev->SetTextureStageState(1, D3DTSS_ALPHAOP, D3DTOP_DISABLE);
    }

    ~ScopedEdgeTimer3DD3DState() {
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
        dev->SetSamplerState(0, D3DSAMP_MINFILTER, samp0Min);
        dev->SetSamplerState(0, D3DSAMP_MAGFILTER, samp0Mag);
        dev->SetSamplerState(0, D3DSAMP_MIPFILTER, samp0Mip);
        dev->SetSamplerState(0, D3DSAMP_ADDRESSU, samp0AddrU);
        dev->SetSamplerState(0, D3DSAMP_ADDRESSV, samp0AddrV);
        dev->SetSamplerState(0, D3DSAMP_SRGBTEXTURE, samp0Srgb);
        if (savedFvf != 0) {
            dev->SetFVF(savedFvf);
        } else if (savedDecl != nullptr) {
            dev->SetVertexDeclaration(savedDecl);
        }
        if (savedDecl != nullptr) savedDecl->Release();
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

static uint8_t ResolveEdgeDirCode(const uint8_t* ws, const uint8_t* cube, int32_t slot, uint8_t prevDir) {
    int32_t axis = *reinterpret_cast<const int32_t*>(cube + 0x18c);
    int32_t dir  = *reinterpret_cast<const int32_t*>(cube + 0x190);
    if (axis != 1 && axis != 2) {
        axis = *reinterpret_cast<const int32_t*>(cube + 0x184);
        dir  = *reinterpret_cast<const int32_t*>(cube + 0x188);
    }
    if (axis == 2) {
        return (dir < 0) ? 0u : 1u;
    }
    if (axis == 1) {
        return (dir > 0) ? 2u : 3u;
    }
    if (prevDir <= 3u) {
        return prevDir;
    }
    int32_t dirFlag = *reinterpret_cast<const int32_t*>(ws + slot * 4 + 0x70);
    return (dirFlag == 0) ? 2u : 0u;
}

static void EmitLocalRect3D(
    std::vector<TimerVert3D>& out,
    const Edge3DSlotState& st,
    float lx, float ly, float lw, float lh,
    D3DCOLOR col
) {
    auto emitVert = [&](float px, float py) {
        constexpr float kScale3D = 0.7f;
        float wx, wy, wz;
        wy = st.smoothY - kScale3D * py;
        if (st.dirCode == 2u || st.dirCode == 3u) {
            wx = st.smoothX + kScale3D * px;
            wz = st.smoothZ;
        } else {
            wx = st.smoothX;
            wz = st.smoothZ - kScale3D * px;
        }
        out.push_back({wx, wy, wz, col});
    };

    emitVert(lx,      ly);
    emitVert(lx + lw, ly);
    emitVert(lx + lw, ly + lh);
    emitVert(lx,      ly);
    emitVert(lx + lw, ly + lh);
    emitVert(lx,      ly + lh);
}

static void EmitGlyph3D(
    std::vector<TimerVert3D>& shadowOut,
    std::vector<TimerVert3D>& fgOut,
    const Edge3DSlotState& st,
    int glyphIdx, float gx, float gy, float scale,
    D3DCOLOR shadowCol, D3DCOLOR fgCol
) {
    if (glyphIdx < 0 || glyphIdx > 10) return;
    int cnt = kGlyphRectCounts[glyphIdx];
    for (int i = 0; i < cnt; ++i) {
        const GlyphRect& r = kGlyphRects[glyphIdx][i];
        float rx = gx + static_cast<float>(r.x) * scale;
        float ry = gy + static_cast<float>(r.y) * scale;
        float rw = static_cast<float>(r.w) * scale;
        float rh = static_cast<float>(r.h) * scale;
        if (rw <= 0.0f || rh <= 0.0f) continue;
        EmitLocalRect3D(shadowOut, st, rx + 2.0f, ry + 2.0f, rw, rh, shadowCol);
        EmitLocalRect3D(fgOut,     st, rx,        ry,        rw, rh, fgCol);
    }
}

static void EmitGlyphQuad3D(
    std::vector<TimerVert3DAA>& out,
    const Edge3DSlotState& st,
    int glyphIdx, float gx, float gy, float scale,
    D3DCOLOR col
) {
    if (glyphIdx < 0 || glyphIdx > 11 || scale <= 0.0f) return;
    float gw = (glyphIdx == 11) ? 1.0f : 3.0f;
    float gh = (glyphIdx == 10) ? 6.0f : ((glyphIdx == 11) ? 1.0f : 5.0f);
    float atlasX = static_cast<float>(glyphIdx * 4);

    float padLocal = (scale * 0.5f > 3.0f) ? (scale * 0.5f) : 3.0f;
    float padCell = padLocal / scale;
    float x0 = gx - padLocal;
    float y0 = gy - padLocal;
    float x1 = gx + gw * scale + padLocal;
    float y1 = gy + gh * scale + padLocal;
    float u0 = -padCell;
    float v0 = -padCell;
    float u1 = gw + padCell;
    float v1 = gh + padCell;

    auto emitVert = [&](float px, float py, float u, float v) {
        constexpr float kScale3D = 0.7f;
        float wy = st.smoothY - kScale3D * py;
        float wx, wz;
        if (st.dirCode == 2u || st.dirCode == 3u) {
            wx = st.smoothX + kScale3D * px;
            wz = st.smoothZ;
        } else {
            wx = st.smoothX;
            wz = st.smoothZ - kScale3D * px;
        }
        out.push_back({wx, wy, wz, col, u, v, atlasX, gw, gh});
    };

    emitVert(x0, y0, u0, v0);
    emitVert(x1, y0, u1, v0);
    emitVert(x1, y1, u1, v1);
    emitVert(x0, y0, u0, v0);
    emitVert(x1, y1, u1, v1);
    emitVert(x0, y1, u0, v1);
}

static const uint8_t* GetRenderCam(const uint8_t* sm) {
    if (sm == nullptr) return nullptr;
    const uint8_t* renderCam = *reinterpret_cast<const uint8_t* const*>(sm + 0x324);
    if (renderCam != nullptr) return renderCam;
    uint32_t camIdx = *reinterpret_cast<const uint32_t*>(sm + 0x330);
    if (camIdx > 2u) camIdx = 2u;
    return *reinterpret_cast<const uint8_t* const*>(sm + 0x30c + camIdx * 12);
}

static bool GetInterpolatedCubePos(const uint8_t* cube, float outPos[3]) {
    if (cube == nullptr) return false;
    uint8_t* model = *reinterpret_cast<uint8_t* const*>(cube + 0x1fc);
    if (model == nullptr) {
        model = *reinterpret_cast<uint8_t* const*>(cube + 0x1f4);
    }
    if (model == nullptr) return false;
    reinterpret_cast<float*(__thiscall*)(uint8_t*, float*)>(0x421400)(model, outPos);
    return true;
}

static void EmitRect2D(
    std::vector<TimerVert2D>& out,
    float x, float y, float w, float h,
    D3DCOLOR col
) {
    float x0 = x - 0.5f;
    float y0 = y - 0.5f;
    float x1 = x + w - 0.5f;
    float y1 = y + h - 0.5f;
    out.push_back({x0, y0, 0.0f, 1.0f, col});
    out.push_back({x1, y0, 0.0f, 1.0f, col});
    out.push_back({x1, y1, 0.0f, 1.0f, col});
    out.push_back({x0, y0, 0.0f, 1.0f, col});
    out.push_back({x1, y1, 0.0f, 1.0f, col});
    out.push_back({x0, y1, 0.0f, 1.0f, col});
}

static void EmitGlyph2D(
    std::vector<TimerVert2D>& shadowOut,
    std::vector<TimerVert2D>& fgOut,
    int glyphIdx, float gx, float gy, float scale, float shadowOff,
    D3DCOLOR shadowCol, D3DCOLOR fgCol
) {
    if (glyphIdx < 0 || glyphIdx > 10) return;
    int cnt = kGlyphRectCounts[glyphIdx];
    for (int i = 0; i < cnt; ++i) {
        const GlyphRect& r = kGlyphRects[glyphIdx][i];
        float rx = gx + static_cast<float>(r.x) * scale;
        float ry = gy + static_cast<float>(r.y) * scale;
        float rw = static_cast<float>(r.w) * scale;
        float rh = static_cast<float>(r.h) * scale;
        if (rw <= 0.0f || rh <= 0.0f) continue;
        EmitRect2D(shadowOut, rx + shadowOff, ry + shadowOff, rw, rh, shadowCol);
        EmitRect2D(fgOut,     rx,             ry,             rw, rh, fgCol);
    }
}

static float ComputeEdgeTimerZoomScaleAtPos(const uint8_t* ws, const float worldPos[3]) {
    uint8_t* sm = GetScreenMgr();
    if (sm == nullptr || ws == nullptr) return 1.0f;

    const uint8_t* cam = GetRenderCam(sm);
    if (cam == nullptr) return 1.0f;

    void** cfgHolder = reinterpret_cast<void**(__cdecl*)()>(0x4764c0)();
    float distToCube = (cfgHolder != nullptr && *cfgHolder != nullptr)
        ? reinterpret_cast<float(__thiscall*)(void*, int32_t)>(0x4408c0)(
              *cfgHolder, *reinterpret_cast<const int32_t*>(ws + 0xc)
          )
        : 0.0f;
    if (distToCube <= 1.0f) return 1.0f;

    constexpr float kSqrt3   = 1.7320508f;
    constexpr float kTan11   = 0.194380309f;
    constexpr float kRefZoom = 1.875f; // config.bcfg zoom.level_1 (standard gameplay zoom)
    float baselineHalfWorldH = kSqrt3 * distToCube * kTan11 * kRefZoom;

    const float* proj = *reinterpret_cast<const float* const*>(cam + 0x304);
    if (proj == nullptr) return 1.0f;

    float m11 = std::fabs(proj[5]);
    float m33 = std::fabs(proj[15]);
    if (m11 < 1e-6f) return 1.0f;

    float curHalfWorldH = 0.0f;
    bool isOrtho = (m33 > 0.5f) || (*reinterpret_cast<const float*>(cam + 0x1c0) <= kOrthoSentinelRadThreshold);
    if (isOrtho) {
        curHalfWorldH = 1.0f / m11;
    } else {
        const float* eye    = reinterpret_cast<const float*>(cam + 0x108);
        const float* lookAt = reinterpret_cast<const float*>(cam + 0x208);
        float fx = lookAt[0] - eye[0];
        float fy = lookAt[1] - eye[1];
        float fz = lookAt[2] - eye[2];
        float lookDist = std::sqrt(fx * fx + fy * fy + fz * fz);
        if (lookDist < 1.0f) return 1.0f;

        float depth = lookDist;
        if (worldPos != nullptr) {
            float d = ((worldPos[0] - eye[0]) * fx +
                       (worldPos[1] - eye[1]) * fy +
                       (worldPos[2] - eye[2]) * fz) / lookDist;
            if (d >= 1.0f) depth = d;
        }
        curHalfWorldH = depth / m11;
    }

    if (curHalfWorldH < 1e-3f) return 1.0f;
    return std::clamp(baselineHalfWorldH / curHalfWorldH, 0.25f, 4.0f);
}

static bool RenderEdgeTimer2DAtPos(
    uint8_t* ws, const float cubePos[3], bool isNormal, int32_t dirFlag,
    int32_t curTicks, float effTicks, float effRise, uint32_t rgb, float opacity
) {
    uint8_t mode = GetEffectiveEdgeTimerMode();
    if (mode == 2u) return true;
    if (ws == nullptr || cubePos == nullptr) return false;

    uint8_t* renderer = GetRenderer();
    IDirect3DDevice9* dev = (renderer != nullptr)
        ? *reinterpret_cast<IDirect3DDevice9**>(renderer + 0xcc)
        : nullptr;
    uint8_t* sm = GetScreenMgr();
    const uint8_t* cam = GetRenderCam(sm);
    if (renderer == nullptr || dev == nullptr || sm == nullptr || cam == nullptr) return false;

    D3DVIEWPORT9 vpRect{};
    if (FAILED(dev->GetViewport(&vpRect)) || vpRect.Width == 0 || vpRect.Height == 0) return false;
    float vpX   = static_cast<float>(vpRect.X);
    float vpY   = static_cast<float>(vpRect.Y);
    float drawW = static_cast<float>(vpRect.Width);
    float drawH = static_cast<float>(vpRect.Height);

    const float* vp = reinterpret_cast<const float*>(cam + 0x22c);
    float cx = cubePos[0] * vp[0] + cubePos[1] * vp[4] + cubePos[2] * vp[8]  + vp[12];
    float cy = cubePos[0] * vp[1] + cubePos[1] * vp[5] + cubePos[2] * vp[9]  + vp[13];
    float cw = cubePos[0] * vp[3] + cubePos[1] * vp[7] + cubePos[2] * vp[11] + vp[15];
    if (std::fabs(cw) < 1e-5f) return false;

    float sx = vpX + drawW * ((cx + cw) / (2.0f * cw));
    float sy = vpY + drawH * (1.0f - (cy + cw) / (2.0f * cw));

    const float* proj = *reinterpret_cast<const float* const*>(cam + 0x304);
    if (proj == nullptr) return false;

    float m11 = std::fabs(proj[5]);
    float m33 = std::fabs(proj[15]);
    if (m11 < 1e-6f) return false;

    float halfWorldH = 0.0f;
    bool isOrtho = (m33 > 0.5f) || (*reinterpret_cast<const float*>(cam + 0x1c0) <= kOrthoSentinelRadThreshold);
    if (isOrtho) {
        halfWorldH = 1.0f / m11;
    } else {
        const float* eye    = reinterpret_cast<const float*>(cam + 0x108);
        const float* lookAt = reinterpret_cast<const float*>(cam + 0x208);
        float fx = lookAt[0] - eye[0];
        float fy = lookAt[1] - eye[1];
        float fz = lookAt[2] - eye[2];
        float lookDist = std::sqrt(fx * fx + fy * fy + fz * fz);
        if (lookDist < 1.0f) return false;
        halfWorldH = lookDist * std::tan(*reinterpret_cast<const float*>(cam + 0x1c0) * 0.5f);
    }

    float worldUnitsPerDrawPx = halfWorldH / (drawH * 0.5f);
    if (worldUnitsPerDrawPx < 1e-5f) return false;

    int32_t offXKey = isNormal
        ? ((dirFlag == 0) ? *reinterpret_cast<const int32_t*>(ws + 0x88) : *reinterpret_cast<const int32_t*>(ws + 0x8c))
        : ((dirFlag == 0) ? *reinterpret_cast<const int32_t*>(ws + 0x90) : *reinterpret_cast<const int32_t*>(ws + 0x94));
    int32_t offYKey = isNormal
        ? *reinterpret_cast<const int32_t*>(ws + 0x98)
        : *reinterpret_cast<const int32_t*>(ws + 0x9c);

    void** cfgHolder = reinterpret_cast<void**(__cdecl*)()>(0x4764c0)();
    if (cfgHolder == nullptr || *cfgHolder == nullptr) return false;
    auto getCfgFloat = reinterpret_cast<float(__thiscall*)(void*, int32_t)>(0x4408c0);
    float offsetX = getCfgFloat(*cfgHolder, offXKey);
    float offsetY = getCfgFloat(*cfgHolder, offYKey);

    float zScale = (mode == 1u) ? ComputeEdgeTimerZoomScaleAtPos(ws, cubePos) : 1.0f;
    float u = (drawH / 450.0f) * zScale;

    sx -= offsetX / worldUnitsPerDrawPx;
    sy -= offsetY / worldUnitsPerDrawPx;
    sy -= effRise * 0.625f * u;
    sx += ((dirFlag == 0) ? -36.0f : 17.0f) * u;

    float t = effTicks + 0.0001f;
    int32_t sec = static_cast<int32_t>(t / 22.0f);
    float rem = t - static_cast<float>(sec) * 22.0f;
    if (rem < 0.0f) rem = 0.0f;
    int32_t cs = std::clamp(static_cast<int32_t>((rem * 100.0f) / 22.0f), 0, 99);

    float bounceF = 5.0f;
    if (curTicks > 10) {
        if (rem < 1.0f)      bounceF = 8.0f;
        else if (rem < 2.0f) bounceF = 8.0f - (rem - 1.0f);
        else if (rem < 3.0f) bounceF = 7.0f - (rem - 2.0f) * 2.0f;
    }

    float op = std::clamp(opacity, 0.0f, 1.0f);
    uint8_t shA = static_cast<uint8_t>(std::lround(170.0f * op));
    uint8_t fgA = static_cast<uint8_t>(std::lround(255.0f * op));
    D3DCOLOR shadowCol = D3DCOLOR_ARGB(shA, 0, 0, 0);
    D3DCOLOR fgCol = D3DCOLOR_ARGB(
        fgA,
        static_cast<uint8_t>((rgb >> 16) & 0xffu),
        static_cast<uint8_t>((rgb >> 8) & 0xffu),
        static_cast<uint8_t>(rgb & 0xffu)
    );

    static std::vector<TimerVert2D> shadowVerts;
    static std::vector<TimerVert2D> fgVerts;
    shadowVerts.clear();
    fgVerts.clear();
    if (shadowVerts.capacity() < 160u) shadowVerts.reserve(160u);
    if (fgVerts.capacity() < 160u) fgVerts.reserve(160u);

    float shadowOff = 1.25f * u;
    float intScale  = bounceF * u;
    float digitStep = 3.0f * intScale;
    float digitY    = sy + (20.0f - 5.0f * bounceF) * u;

    EmitGlyph2D(shadowVerts, fgVerts, sec % 10, sx - 2.0f * u - digitStep, digitY, intScale, shadowOff, shadowCol, fgCol);
    if (sec >= 10) {
        EmitGlyph2D(shadowVerts, fgVerts, (sec / 10) % 10, sx - 4.0f * u - 2.0f * digitStep, digitY, intScale, shadowOff, shadowCol, fgCol);
    }
    if (sec >= 100) {
        EmitGlyph2D(shadowVerts, fgVerts, (sec / 100) % 10, sx - 6.0f * u - 3.0f * digitStep, digitY, intScale, shadowOff, shadowCol, fgCol);
    }

    if (g_timeFmt != 0) {
        float dotX = sx + 1.0f * u;
        float dotY = sy + 17.0f * u;
        float dotS = 4.0f * u;
        EmitRect2D(shadowVerts, dotX + shadowOff, dotY + shadowOff, dotS, dotS, shadowCol);
        EmitRect2D(fgVerts,     dotX,             dotY,             dotS, dotS, fgCol);
    } else {
        EmitGlyph2D(shadowVerts, fgVerts, 10, sx, sy, u, shadowOff, shadowCol, fgCol);
    }

    float csScale = 4.0f * u;
    float csY     = sy + 1.0f * u;
    EmitGlyph2D(shadowVerts, fgVerts, cs / 10, sx + 6.0f * u,  csY, csScale, shadowOff, shadowCol, fgCol);
    EmitGlyph2D(shadowVerts, fgVerts, cs % 10, sx + 21.0f * u, csY, csScale, shadowOff, shadowCol, fgCol);

    if (shadowVerts.empty() && fgVerts.empty()) return true;

    reinterpret_cast<void(__thiscall*)(void*)>(0x407410)(renderer);
    ScopedEdgeTimer2DD3DState guard(dev);
    if (!shadowVerts.empty()) {
        dev->DrawPrimitiveUP(
            D3DPT_TRIANGLELIST,
            static_cast<UINT>(shadowVerts.size() / 3u),
            shadowVerts.data(),
            sizeof(TimerVert2D)
        );
    }
    if (!fgVerts.empty()) {
        dev->DrawPrimitiveUP(
            D3DPT_TRIANGLELIST,
            static_cast<UINT>(fgVerts.size() / 3u),
            fgVerts.data(),
            sizeof(TimerVert2D)
        );
    }
    return true;
}

static bool __cdecl RenderEdgeTimer2D_Impl(uint8_t* ws, int32_t slot) {
    uint8_t mode = GetEffectiveEdgeTimerMode();
    if (mode == 2u) return true;
    if (ws == nullptr || slot < 0 || slot > 1) return false;

    const uint8_t* cube = *reinterpret_cast<const uint8_t* const*>(ws + 0x34 + slot * 4);
    float cubePos[3]{};
    if (!GetInterpolatedCubePos(cube, cubePos)) return false;

    bool isNormal = (*reinterpret_cast<const int32_t*>(cube + 0x138) == 1);
    int32_t dirFlag = *reinterpret_cast<const int32_t*>(ws + slot * 4 + 0x70);
    int32_t curTicks = *reinterpret_cast<const int32_t*>(ws + slot * 4 + 0x78);

    float effTicks = 0.0f;
    float effRise = 0.0f;
    uint32_t rgb = 0xffffffu;
    GetEdgeTimerSmoothState(ws, slot, &effTicks, &effRise, &rgb);

    return RenderEdgeTimer2DAtPos(ws, cubePos, isNormal, dirFlag, curTicks, effTicks, effRise, rgb, 1.0f);
}

static void __declspec(naked) hk_renderHudTimerCall() {
    // At 0x47b648 & 0x47b671: replaces `call 0x47ac20` (__thiscall with 1 stack arg -> ret 4)
    __asm {
        push ecx
        push DWORD PTR [esp + 8]
        push ecx
        call RenderEdgeTimer2D_Impl
        add esp, 8
        pop ecx
        test al, al
        jne rht_done
        mov eax, 0x47ac20
        jmp eax
    rht_done:
        ret 4
    }
}

} // namespace

namespace edgemod {

float __cdecl ComputeEdgeTimerZoomScale(const uint8_t* ws, int32_t slot) {
    if (ws == nullptr || slot < 0 || slot > 1) return 1.0f;
    uint8_t* cube = *reinterpret_cast<uint8_t* const*>(ws + 0x34 + slot * 4);
    float cubePos[3]{};
    const float* posPtr = GetInterpolatedCubePos(cube, cubePos) ? cubePos : nullptr;
    return ComputeEdgeTimerZoomScaleAtPos(ws, posPtr);
}

void __cdecl RenderGhostEdgeTimer2D(uint8_t* ws) {
    if (GetEffectiveEdgeTimerMode() == 2u) return;
    GhostEdgeTimerState states[3]{};
    int cnt = GetGhostEdgeTimerStates(states);
    for (int i = cnt - 1; i >= 0; --i) {
        const GhostEdgeTimerState& gst = states[i];
        if (!gst.active) continue;
        RenderEdgeTimer2DAtPos(
            ws, gst.worldPos, gst.isNormal, gst.dirFlag,
            gst.curTicks, gst.effTicks, gst.effRise, gst.rgb, gst.opacity
        );
    }
}

void __cdecl RenderEdgeTimer3D() {
    if (GetEffectiveEdgeTimerMode() != 2u) {
        ResetEdge3DState();
        return;
    }

    uint8_t* ws = GetWorldScreen();
    uint8_t* renderer = GetRenderer();
    IDirect3DDevice9* dev = (renderer != nullptr)
        ? *reinterpret_cast<IDirect3DDevice9**>(renderer + 0xcc)
        : nullptr;
    if (ws == nullptr || dev == nullptr || ws[0x2120] == 0u) {
        ResetEdge3DState();
        return;
    }

    bool anyActive = (ws[0x6c] != 0u) || (ws[0x6d] != 0u && ws[0x48] != 0u);
    GhostEdgeTimerState ghostStates[3]{};
    int ghostCnt = GetGhostEdgeTimerStates(ghostStates);
    if (!anyActive) {
        for (int i = 0; i < ghostCnt; ++i) {
            if (ghostStates[i].active) {
                anyActive = true;
                break;
            }
        }
    }
    if (!anyActive) {
        ResetEdge3DState();
        return;
    }

    D3DMATRIX view{}, proj{};
    bool useAA = EnsureEdgeTimer3DResources(dev) &&
                 SUCCEEDED(dev->GetTransform(D3DTS_VIEW, &view)) &&
                 SUCCEEDED(dev->GetTransform(D3DTS_PROJECTION, &proj));

    static std::vector<TimerVert3DAA> shadowVertsAA;
    static std::vector<TimerVert3DAA> fgVertsAA;
    static std::vector<TimerVert3D> shadowVerts;
    static std::vector<TimerVert3D> fgVerts;
    shadowVertsAA.clear();
    fgVertsAA.clear();
    shadowVerts.clear();
    fgVerts.clear();
    if (useAA) {
        if (shadowVertsAA.capacity() < 64u) shadowVertsAA.reserve(64u);
        if (fgVertsAA.capacity() < 64u) fgVertsAA.reserve(64u);
    } else {
        if (shadowVerts.capacity() < 256u) shadowVerts.reserve(256u);
        if (fgVerts.capacity() < 256u) fgVerts.reserve(256u);
    }

    auto emitTimer3D = [&](
        const Edge3DSlotState& st, bool isNormal,
        int32_t curTicks, float effTicks, uint32_t rgb, float opacity
    ) {
        float originX = (st.dirCode == 1u || st.dirCode == 2u)
            ? (isNormal ? -90.0f : -60.0f)
            : (isNormal ?  60.0f :  30.0f);
        float originY = (st.dirCode == 1u)
            ? -60.0f
            : ((st.dirCode == 3u) ? -45.0f : 0.0f);

        float t = effTicks + 0.0001f;
        int32_t sec = static_cast<int32_t>(t / 22.0f);
        float rem = t - static_cast<float>(sec) * 22.0f;
        if (rem < 0.0f) rem = 0.0f;
        int32_t cs = std::clamp(static_cast<int32_t>((rem * 100.0f) / 22.0f), 0, 99);

        float bounceF = 5.0f;
        if (curTicks > 10) {
            if (rem < 1.0f)      bounceF = 8.0f;
            else if (rem < 2.0f) bounceF = 8.0f - (rem - 1.0f);
            else if (rem < 3.0f) bounceF = 7.0f - (rem - 2.0f) * 2.0f;
        }

        float op = std::clamp(opacity, 0.0f, 1.0f);
        uint8_t shA = static_cast<uint8_t>(std::lround(170.0f * op));
        uint8_t fgA = static_cast<uint8_t>(std::lround(255.0f * op));
        D3DCOLOR shadowCol = D3DCOLOR_ARGB(shA, 0, 0, 0);
        D3DCOLOR fgCol = D3DCOLOR_ARGB(
            fgA,
            static_cast<uint8_t>((rgb >> 16) & 0xffu),
            static_cast<uint8_t>((rgb >> 8) & 0xffu),
            static_cast<uint8_t>(rgb & 0xffu)
        );

        float digitStep = 3.0f * bounceF;
        float digitY = originY - 5.0f * bounceF + 20.0f;

        if (useAA) {
            auto emitPairAA = [&](int glyphIdx, float gx, float gy, float scale) {
                EmitGlyphQuad3D(shadowVertsAA, st, glyphIdx, gx + 2.0f, gy + 2.0f, scale, shadowCol);
                EmitGlyphQuad3D(fgVertsAA,     st, glyphIdx, gx,        gy,        scale, fgCol);
            };
            emitPairAA(sec % 10, originX - 2.0f - digitStep, digitY, bounceF);
            if (sec >= 10) {
                emitPairAA((sec / 10) % 10, originX - 4.0f - 2.0f * digitStep, digitY, bounceF);
            }
            if (sec >= 100) {
                emitPairAA((sec / 100) % 10, originX - 6.0f - 3.0f * digitStep, digitY, bounceF);
            }
            if (g_timeFmt != 0) {
                emitPairAA(11, originX + 1.0f, originY + 17.0f, 4.0f);
            } else {
                emitPairAA(10, originX, originY, 1.0f);
            }
            emitPairAA(cs / 10, originX + 6.0f,  originY + 1.0f, 4.0f);
            emitPairAA(cs % 10, originX + 21.0f, originY + 1.0f, 4.0f);
        } else {
            EmitGlyph3D(shadowVerts, fgVerts, st, sec % 10, originX - 2.0f - digitStep, digitY, bounceF, shadowCol, fgCol);
            if (sec >= 10) {
                EmitGlyph3D(shadowVerts, fgVerts, st, (sec / 10) % 10, originX - 4.0f - 2.0f * digitStep, digitY, bounceF, shadowCol, fgCol);
            }
            if (sec >= 100) {
                EmitGlyph3D(shadowVerts, fgVerts, st, (sec / 100) % 10, originX - 6.0f - 3.0f * digitStep, digitY, bounceF, shadowCol, fgCol);
            }

            if (g_timeFmt != 0) {
                float dotX = originX + 1.0f;
                float dotY = originY + 17.0f; // baseline (0,4,1,1) * 4 at originY + 1 -> y = originY + 17, size 4x4
                EmitLocalRect3D(shadowVerts, st, dotX + 2.0f, dotY + 2.0f, 4.0f, 4.0f, shadowCol);
                EmitLocalRect3D(fgVerts,     st, dotX,        dotY,        4.0f, 4.0f, fgCol);
            } else {
                EmitGlyph3D(shadowVerts, fgVerts, st, 10, originX, originY, 1.0f, shadowCol, fgCol);
            }

            EmitGlyph3D(shadowVerts, fgVerts, st, cs / 10, originX + 6.0f,  originY + 1.0f, 4.0f, shadowCol, fgCol);
            EmitGlyph3D(shadowVerts, fgVerts, st, cs % 10, originX + 21.0f, originY + 1.0f, 4.0f, shadowCol, fgCol);
        }
    };

    // Emit translucent Ghost 3D Edge Timers first so player/dark-cube timers draw cleanly on top
    {
        for (int i = ghostCnt - 1; i >= 0; --i) {
            const GhostEdgeTimerState& gst = ghostStates[i];
            if (!gst.active) continue;
            Edge3DSlotState ghostSt{};
            ghostSt.active  = true;
            ghostSt.dirCode = gst.dirCode & 3u;
            ghostSt.smoothX = gst.worldPos[0];
            ghostSt.smoothY = gst.worldPos[1] + gst.effRise - 15.0f;
            ghostSt.smoothZ = gst.worldPos[2];
            emitTimer3D(ghostSt, gst.isNormal, gst.curTicks, gst.effTicks, gst.rgb, gst.opacity);
        }
    }

    for (int32_t slot = 0; slot < 2; ++slot) {
        Edge3DSlotState& st = g_slotState[slot];
        bool slotActive = (slot == 0)
            ? (ws[0x6c] != 0u)
            : (ws[0x6d] != 0u && ws[0x48] != 0u);
        if (!slotActive) {
            st.active = false;
            continue;
        }

        uint8_t* cube = *reinterpret_cast<uint8_t* const*>(ws + 0x34 + slot * 4);
        float cubePos[3]{};
        if (!GetInterpolatedCubePos(cube, cubePos)) {
            st.active = false;
            continue;
        }

        int32_t curTicks = *reinterpret_cast<const int32_t*>(ws + slot * 4 + 0x78);
        if (!st.active || curTicks <= 1) {
            st.dirCode = ResolveEdgeDirCode(ws, cube, slot, 255u);
        } else {
            st.dirCode = ResolveEdgeDirCode(ws, cube, slot, st.dirCode);
        }

        float effTicks = 0.0f;
        float effRise = 0.0f;
        uint32_t rgb = 0xffffffu;
        GetEdgeTimerSmoothState(ws, slot, &effTicks, &effRise, &rgb);

        st.smoothX = cubePos[0];
        st.smoothY = cubePos[1] + effRise - 15.0f;
        st.smoothZ = cubePos[2];
        st.active = true;

        bool isNormal = (*reinterpret_cast<const int32_t*>(cube + 0x138) == 1);
        emitTimer3D(st, isNormal, curTicks, effTicks, rgb, 1.0f);
    }

    if (useAA) {
        if (shadowVertsAA.empty() && fgVertsAA.empty()) return;

        ScopedEdgeTimer3DD3DState guard(dev);
        D3DMATRIX vp = MulMat4Et(view, proj);
        dev->SetVertexDeclaration(s_etRes.vertDecl);
        dev->SetVertexShader(s_etRes.vs);
        dev->SetPixelShader(s_etRes.ps);
        dev->SetVertexShaderConstantF(0, &vp._11, 4);
        dev->SetTexture(0, s_etRes.glyphTex);
        dev->SetSamplerState(0, D3DSAMP_MINFILTER, D3DTEXF_POINT);
        dev->SetSamplerState(0, D3DSAMP_MAGFILTER, D3DTEXF_POINT);
        dev->SetSamplerState(0, D3DSAMP_MIPFILTER, D3DTEXF_NONE);
        dev->SetSamplerState(0, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP);
        dev->SetSamplerState(0, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP);
        dev->SetSamplerState(0, D3DSAMP_SRGBTEXTURE, 0);
        if (!shadowVertsAA.empty()) {
            dev->DrawPrimitiveUP(
                D3DPT_TRIANGLELIST,
                static_cast<UINT>(shadowVertsAA.size() / 3u),
                shadowVertsAA.data(),
                sizeof(TimerVert3DAA)
            );
        }
        if (!fgVertsAA.empty()) {
            dev->DrawPrimitiveUP(
                D3DPT_TRIANGLELIST,
                static_cast<UINT>(fgVertsAA.size() / 3u),
                fgVertsAA.data(),
                sizeof(TimerVert3DAA)
            );
        }
        return;
    }

    if (shadowVerts.empty() && fgVerts.empty()) return;

    ScopedEdgeTimer3DD3DState guard(dev);
    if (!shadowVerts.empty()) {
        dev->DrawPrimitiveUP(
            D3DPT_TRIANGLELIST,
            static_cast<UINT>(shadowVerts.size() / 3u),
            shadowVerts.data(),
            sizeof(TimerVert3D)
        );
    }
    if (!fgVerts.empty()) {
        dev->DrawPrimitiveUP(
            D3DPT_TRIANGLELIST,
            static_cast<UINT>(fgVerts.size() / 3u),
            fgVerts.data(),
            sizeof(TimerVert3D)
        );
    }
}

void __cdecl ReleaseEdgeTimer3DResources() {
    s_etRes.ReleaseAll();
}

} // namespace edgemod

void RegisterEdgeTimer() {
    // Skip 2D HUD timer draw calls in WorldScreen::render when g_edgeTimerMode == 2 (3D)
    static const uint8_t exHud0[5] = {0xe8, 0xd3, 0xf5, 0xff, 0xff};
    RegRelCall(0x47b648, exHud0, 5, 5, &hk_renderHudTimerCall);

    static const uint8_t exHud1[5] = {0xe8, 0xaa, 0xf5, 0xff, 0xff};
    RegRelCall(0x47b671, exHud1, 5, 5, &hk_renderHudTimerCall);
}
