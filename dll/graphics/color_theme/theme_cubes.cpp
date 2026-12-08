#include "graphics/color_theme/theme_shared.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <vector>

namespace edgemod {

// ---------------------------------------------------------------------------
// Cube Overlap Visual Effects (PC linear fade / Mobile 3x3x3 dissolve / Java opaque)
// Shared by Solid Dark Cube and Solid Ghost Cubes (GHOST_STYLE_SOLID).
// ---------------------------------------------------------------------------
namespace {

struct OverlapVert {
    float    x, y, z;
    D3DCOLOR col;
};
constexpr DWORD kOverlapFvf = D3DFVF_XYZ | D3DFVF_DIFFUSE;

struct SavedOverlapD3DState {
    IDirect3DDevice9* dev = nullptr;
    bool valid = false;
    D3DMATRIX savedWorld{};
    DWORD rsLighting = 0, rsCull = 0, rsZEnable = 0, rsZWrite = 0;
    DWORD rsAlphaBlend = 0, rsSrcBlend = 0, rsDstBlend = 0;
    DWORD rsAlphaTest = 0, rsFog = 0, rsSpecular = 0;
    DWORD rsColorVert = 0, rsDiffuseSrc = 0, rsShadeMode = 0;
    DWORD tss0ColorOp = 0, tss0ColorArg1 = 0, tss0AlphaOp = 0, tss0AlphaArg1 = 0;
    DWORD tss1ColorOp = 0, tss1AlphaOp = 0;
    DWORD savedFvf = 0;
    IDirect3DVertexDeclaration9* savedDecl = nullptr;
    IDirect3DBaseTexture9*       savedTex0 = nullptr;
    IDirect3DVertexShader9*      savedVs   = nullptr;
    IDirect3DPixelShader9*       savedPs   = nullptr;

    explicit SavedOverlapD3DState(IDirect3DDevice9* d) : dev(d) {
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
        dev->SetFVF(kOverlapFvf);
        dev->SetRenderState(D3DRS_LIGHTING, FALSE);
        dev->SetRenderState(D3DRS_SPECULARENABLE, FALSE);
        dev->SetRenderState(D3DRS_ALPHATESTENABLE, FALSE);
        dev->SetRenderState(D3DRS_COLORVERTEX, TRUE);
        dev->SetRenderState(D3DRS_DIFFUSEMATERIALSOURCE, D3DMCS_COLOR1);
        dev->SetRenderState(D3DRS_SHADEMODE, D3DSHADE_GOURAUD);
        dev->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE);
        dev->SetRenderState(D3DRS_ZENABLE, TRUE);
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

    ~SavedOverlapD3DState() {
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

struct SavedStencilShadowD3DState {
    IDirect3DDevice9* dev = nullptr;
    bool valid = false;
    D3DMATRIX savedWorld{};
    DWORD rsLighting = 0, rsCull = 0, rsZEnable = 0, rsZWrite = 0;
    DWORD rsAlphaBlend = 0, rsSrcBlend = 0, rsDstBlend = 0, rsAlphaTest = 0;
    DWORD rsFog = 0, rsSpecular = 0, rsColorVert = 0, rsDiffuseSrc = 0, rsShadeMode = 0;
    DWORD rsColorWrite = 0x0Fu;
    DWORD rsStencilEn = 0, rsTwoSided = 0, rsStencilFunc = 0, rsCcwFunc = 0;
    DWORD rsStencilRef = 0, rsStencilMask = 0, rsStencilWriteMask = 0;
    DWORD rsStencilFail = 0, rsStencilZFail = 0, rsStencilPass = 0;
    DWORD rsCcwFail = 0, rsCcwZFail = 0, rsCcwPass = 0;
    DWORD tss0ColorOp = 0, tss0ColorArg1 = 0, tss0AlphaOp = 0, tss0AlphaArg1 = 0;
    DWORD tss1ColorOp = 0, tss1AlphaOp = 0;
    DWORD savedFvf = 0;
    IDirect3DVertexDeclaration9* savedDecl = nullptr;
    IDirect3DBaseTexture9*       savedTex0 = nullptr;
    IDirect3DVertexShader9*      savedVs   = nullptr;
    IDirect3DPixelShader9*       savedPs   = nullptr;

    explicit SavedStencilShadowD3DState(IDirect3DDevice9* d) : dev(d) {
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
        dev->GetRenderState(D3DRS_COLORWRITEENABLE, &rsColorWrite);
        dev->GetRenderState(D3DRS_STENCILENABLE, &rsStencilEn);
        dev->GetRenderState(D3DRS_TWOSIDEDSTENCILMODE, &rsTwoSided);
        dev->GetRenderState(D3DRS_STENCILFUNC, &rsStencilFunc);
        dev->GetRenderState(D3DRS_CCW_STENCILFUNC, &rsCcwFunc);
        dev->GetRenderState(D3DRS_STENCILREF, &rsStencilRef);
        dev->GetRenderState(D3DRS_STENCILMASK, &rsStencilMask);
        dev->GetRenderState(D3DRS_STENCILWRITEMASK, &rsStencilWriteMask);
        dev->GetRenderState(D3DRS_STENCILFAIL, &rsStencilFail);
        dev->GetRenderState(D3DRS_STENCILZFAIL, &rsStencilZFail);
        dev->GetRenderState(D3DRS_STENCILPASS, &rsStencilPass);
        dev->GetRenderState(D3DRS_CCW_STENCILFAIL, &rsCcwFail);
        dev->GetRenderState(D3DRS_CCW_STENCILZFAIL, &rsCcwZFail);
        dev->GetRenderState(D3DRS_CCW_STENCILPASS, &rsCcwPass);
        dev->GetTextureStageState(0, D3DTSS_COLOROP, &tss0ColorOp);
        dev->GetTextureStageState(0, D3DTSS_COLORARG1, &tss0ColorArg1);
        dev->GetTextureStageState(0, D3DTSS_ALPHAOP, &tss0AlphaOp);
        dev->GetTextureStageState(0, D3DTSS_ALPHAARG1, &tss0AlphaArg1);
        dev->GetTextureStageState(1, D3DTSS_COLOROP, &tss1ColorOp);
        dev->GetTextureStageState(1, D3DTSS_ALPHAOP, &tss1AlphaOp);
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
        dev->SetFVF(kOverlapFvf);
        dev->SetRenderState(D3DRS_LIGHTING, FALSE);
        dev->SetRenderState(D3DRS_FOGENABLE, FALSE);
        dev->SetRenderState(D3DRS_SPECULARENABLE, FALSE);
        dev->SetRenderState(D3DRS_ALPHATESTENABLE, FALSE);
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

    ~SavedStencilShadowD3DState() {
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
        dev->SetRenderState(D3DRS_COLORWRITEENABLE, rsColorWrite);
        dev->SetRenderState(D3DRS_STENCILENABLE, rsStencilEn);
        dev->SetRenderState(D3DRS_TWOSIDEDSTENCILMODE, rsTwoSided);
        dev->SetRenderState(D3DRS_STENCILFUNC, rsStencilFunc);
        dev->SetRenderState(D3DRS_CCW_STENCILFUNC, rsCcwFunc);
        dev->SetRenderState(D3DRS_STENCILREF, rsStencilRef);
        dev->SetRenderState(D3DRS_STENCILMASK, rsStencilMask);
        dev->SetRenderState(D3DRS_STENCILWRITEMASK, rsStencilWriteMask);
        dev->SetRenderState(D3DRS_STENCILFAIL, rsStencilFail);
        dev->SetRenderState(D3DRS_STENCILZFAIL, rsStencilZFail);
        dev->SetRenderState(D3DRS_STENCILPASS, rsStencilPass);
        dev->SetRenderState(D3DRS_CCW_STENCILFAIL, rsCcwFail);
        dev->SetRenderState(D3DRS_CCW_STENCILZFAIL, rsCcwZFail);
        dev->SetRenderState(D3DRS_CCW_STENCILPASS, rsCcwPass);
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

inline void OverlapTransformRot3(const float r[3][3], float x, float y, float z, float out[3]) {
    out[0] = x * r[0][0] + y * r[1][0] + z * r[2][0];
    out[1] = x * r[0][1] + y * r[1][1] + z * r[2][1];
    out[2] = x * r[0][2] + y * r[1][2] + z * r[2][2];
}

struct OverlapLiveLighting {
    bool  valid = false;
    float baseR = 0.0f, baseG = 0.0f, baseB = 0.0f;
    float matDiff[3] = {0.0f, 0.0f, 0.0f};
    struct DirLight {
        float toLight[3];
        float diff[3];
    };
    DirLight lights[2]{};
    int      lightCount = 0;
};

static OverlapLiveLighting CaptureLiveD3DLighting(IDirect3DDevice9* dev, const uint8_t* mat) {
    OverlapLiveLighting out{};
    if (dev == nullptr || mat == nullptr) return out;

    const auto* d3dMat = reinterpret_cast<const D3DMATERIAL9*>(mat + 0x60);
    DWORD globAmbDw = 0;
    dev->GetRenderState(D3DRS_AMBIENT, &globAmbDw);
    float gaR = static_cast<float>((globAmbDw >> 16) & 0xffu) / 255.0f;
    float gaG = static_cast<float>((globAmbDw >> 8) & 0xffu) / 255.0f;
    float gaB = static_cast<float>(globAmbDw & 0xffu) / 255.0f;

    out.baseR = d3dMat->Emissive.r + gaR * d3dMat->Ambient.r;
    out.baseG = d3dMat->Emissive.g + gaG * d3dMat->Ambient.g;
    out.baseB = d3dMat->Emissive.b + gaB * d3dMat->Ambient.b;
    out.matDiff[0] = d3dMat->Diffuse.r;
    out.matDiff[1] = d3dMat->Diffuse.g;
    out.matDiff[2] = d3dMat->Diffuse.b;

    for (DWORD i = 0; i < 2; ++i) {
        BOOL enabled = FALSE;
        D3DLIGHT9 l{};
        if (FAILED(dev->GetLightEnable(i, &enabled)) || !enabled) continue;
        if (FAILED(dev->GetLight(i, &l))) continue;
        out.baseR += l.Ambient.r * d3dMat->Ambient.r;
        out.baseG += l.Ambient.g * d3dMat->Ambient.g;
        out.baseB += l.Ambient.b * d3dMat->Ambient.b;

        float lx = -l.Direction.x;
        float ly = -l.Direction.y;
        float lz = -l.Direction.z;
        float len = std::sqrt(lx * lx + ly * ly + lz * lz);
        if (len > 1e-5f) {
            auto& dl = out.lights[out.lightCount++];
            dl.toLight[0] = lx / len;
            dl.toLight[1] = ly / len;
            dl.toLight[2] = lz / len;
            dl.diff[0] = l.Diffuse.r;
            dl.diff[1] = l.Diffuse.g;
            dl.diff[2] = l.Diffuse.b;
        }
    }
    out.valid = true;
    return out;
}

struct PreparedOverlapCubeBasis {
    bool     isOrtho = false;
    float    orthoToCam[3]{};
    float    camPos[3]{};
    float    wn[6][3]{};
    float    unitVerts[6][4][3]{};
    uint32_t faceRgb[6]{}; // 0x00RRGGBB
    bool     orthoVisible[6]{};
};

static void PrepareOverlapCubeBasis(
    PreparedOverlapCubeBasis* out,
    const float rot[3][3],
    const D3DMATRIX& view, const D3DMATRIX& proj,
    bool useDarkCubeThemeShading, const OverlapLiveLighting* liveLit,
    uint8_t darkStyle, uint8_t themeIdx,
    float baseR, float baseG, float baseB
) {
    struct FaceDef {
        float n[3];
        float v[4][3];
    };
    static constexpr FaceDef kUnitFaces[6] = {
        {{ 1.f,  0.f,  0.f}, {{ 1.f, -1.f,  1.f}, { 1.f, -1.f, -1.f}, { 1.f,  1.f, -1.f}, { 1.f,  1.f,  1.f}}},
        {{-1.f,  0.f,  0.f}, {{-1.f, -1.f, -1.f}, {-1.f, -1.f,  1.f}, {-1.f,  1.f,  1.f}, {-1.f,  1.f, -1.f}}},
        {{ 0.f,  1.f,  0.f}, {{-1.f,  1.f,  1.f}, { 1.f,  1.f,  1.f}, { 1.f,  1.f, -1.f}, {-1.f,  1.f, -1.f}}},
        {{ 0.f, -1.f,  0.f}, {{-1.f, -1.f, -1.f}, { 1.f, -1.f, -1.f}, { 1.f, -1.f,  1.f}, {-1.f, -1.f,  1.f}}},
        {{ 0.f,  0.f,  1.f}, {{-1.f, -1.f,  1.f}, { 1.f, -1.f,  1.f}, { 1.f,  1.f,  1.f}, {-1.f,  1.f,  1.f}}},
        {{ 0.f,  0.f, -1.f}, {{ 1.f, -1.f, -1.f}, {-1.f, -1.f, -1.f}, {-1.f,  1.f, -1.f}, { 1.f,  1.f, -1.f}}},
    };

    out->isOrtho = (std::fabs(proj._44) > 0.5f);
    out->orthoToCam[0] = view._13;
    out->orthoToCam[1] = view._23;
    out->orthoToCam[2] = view._33;
    out->camPos[0] = -(view._41 * view._11 + view._42 * view._12 + view._43 * view._13);
    out->camPos[1] = -(view._41 * view._21 + view._42 * view._22 + view._43 * view._23);
    out->camPos[2] = -(view._41 * view._31 + view._42 * view._32 + view._43 * view._33);

    constexpr float kLx = 0.43273109f;
    constexpr float kLy = 0.72121847f;
    constexpr float kLz = 0.54091382f;
    constexpr float kPcLx = 0.3600000f;
    constexpr float kPcLy = 0.7500000f;
    constexpr float kPcLz = 0.5548874f;

    for (int f = 0; f < 6; ++f) {
        float* wn = out->wn[f];
        OverlapTransformRot3(rot, kUnitFaces[f].n[0], kUnitFaces[f].n[1], kUnitFaces[f].n[2], wn);
        out->orthoVisible[f] = (wn[0] * out->orthoToCam[0] + wn[1] * out->orthoToCam[1] + wn[2] * out->orthoToCam[2] > 0.0f);
        if (out->isOrtho && !out->orthoVisible[f]) continue;

        int ri = 0, gi = 0, bi = 0;
        if (useDarkCubeThemeShading) {
            if (liveLit != nullptr && liveLit->valid) {
                float r = liveLit->baseR;
                float g = liveLit->baseG;
                float b = liveLit->baseB;
                for (int li = 0; li < liveLit->lightCount; ++li) {
                    const auto& dl = liveLit->lights[li];
                    float ndotl = (std::max)(0.0f, wn[0] * dl.toLight[0] + wn[1] * dl.toLight[1] + wn[2] * dl.toLight[2]);
                    r += ndotl * dl.diff[0] * liveLit->matDiff[0];
                    g += ndotl * dl.diff[1] * liveLit->matDiff[1];
                    b += ndotl * dl.diff[2] * liveLit->matDiff[2];
                }
                ri = std::clamp(static_cast<int>(std::lround(r * 255.0f)), 0, 255);
                gi = std::clamp(static_cast<int>(std::lround(g * 255.0f)), 0, 255);
                bi = std::clamp(static_cast<int>(std::lround(b * 255.0f)), 0, 255);
            } else if (darkStyle == 1u) {
                float ndotl = (std::max)(0.0f, wn[0] * kLx + wn[1] * kLy + wn[2] * kLz);
                float coeff = (themeIdx < 2u) ? 0.35f : 0.20f;
                float u = ndotl * 1.25f;
                float vLow = coeff * (u * u) * 0.80f * 255.0f;
                float hiCoeff = (themeIdx < 2u) ? 0.65f : ((ndotl > 0.90f) ? 0.80f : 0.65f);
                float vHigh = hiCoeff * ndotl * 255.0f;
                float val = vLow;
                if (ndotl >= 0.80f) {
                    val = vHigh;
                } else if (ndotl >= 0.70f) {
                    float t = (ndotl - 0.70f) / 0.10f;
                    val = vLow * (1.0f - t) + vHigh * t;
                }
                int vi = std::clamp(static_cast<int>(std::lround(val)), 0, 255);
                ri = gi = bi = vi;
            } else {
                float ndotl = (std::max)(0.0f, wn[0] * kPcLx + wn[1] * kPcLy + wn[2] * kPcLz);
                int vi = std::clamp(static_cast<int>(std::lround(20.0f + 30.5f * ndotl)), 0, 255);
                ri = gi = bi = vi;
            }
        } else {
            float ndotl = (std::max)(0.0f, wn[0] * kLx + wn[1] * kLy + wn[2] * kLz);
            float shade = 0.36f + 0.64f * ndotl;
            ri = std::clamp(static_cast<int>(std::lround(baseR * shade + ndotl * 20.0f)), 0, 255);
            gi = std::clamp(static_cast<int>(std::lround(baseG * shade + ndotl * 18.0f)), 0, 255);
            bi = std::clamp(static_cast<int>(std::lround(baseB * shade + ndotl * 14.0f)), 0, 255);
        }
        out->faceRgb[f] = (static_cast<uint32_t>(ri) << 16)
                        | (static_cast<uint32_t>(gi) << 8)
                        | static_cast<uint32_t>(bi);
        for (int i = 0; i < 4; ++i) {
            OverlapTransformRot3(rot, kUnitFaces[f].v[i][0], kUnitFaces[f].v[i][1], kUnitFaces[f].v[i][2], out->unitVerts[f][i]);
        }
    }
}

static void EmitOverlapCubeVertsPrepared(
    std::vector<OverlapVert>& out,
    const PreparedOverlapCubeBasis& basis,
    const float center[3], float half, float alpha
) {
    if (half <= 0.02f || alpha <= 0.002f) return;
    int ai = std::clamp(static_cast<int>(std::lround(alpha * 255.0f)), 0, 255);
    if (ai <= 0) return;
    const uint32_t aMask = static_cast<uint32_t>(ai) << 24;

    for (int f = 0; f < 6; ++f) {
        if (basis.isOrtho) {
            if (!basis.orthoVisible[f]) continue;
        } else {
            const float* wn = basis.wn[f];
            float fcx = center[0] + wn[0] * half;
            float fcy = center[1] + wn[1] * half;
            float fcz = center[2] + wn[2] * half;
            if (wn[0] * (basis.camPos[0] - fcx) + wn[1] * (basis.camPos[1] - fcy) + wn[2] * (basis.camPos[2] - fcz) <= 0.0f) {
                continue;
            }
        }
        D3DCOLOR col = aMask | basis.faceRgb[f];
        float wv[4][3];
        for (int i = 0; i < 4; ++i) {
            wv[i][0] = center[0] + basis.unitVerts[f][i][0] * half;
            wv[i][1] = center[1] + basis.unitVerts[f][i][1] * half;
            wv[i][2] = center[2] + basis.unitVerts[f][i][2] * half;
        }
        out.push_back({wv[0][0], wv[0][1], wv[0][2], col});
        out.push_back({wv[1][0], wv[1][1], wv[1][2], col});
        out.push_back({wv[2][0], wv[2][1], wv[2][2], col});
        out.push_back({wv[0][0], wv[0][1], wv[0][2], col});
        out.push_back({wv[2][0], wv[2][1], wv[2][2], col});
        out.push_back({wv[3][0], wv[3][1], wv[3][2], col});
    }
}

static bool g_darkShadowEnqueuedByEngine = false;

} // namespace

float __cdecl StepOverlapQpcDt(OverlapQpcClock* clk, bool allowAdvance) {
    if (clk == nullptr) return 0.0f;
    LARGE_INTEGER now{};
    if (!clk->init) {
        QueryPerformanceFrequency(&clk->freq);
        QueryPerformanceCounter(&clk->last);
        clk->init = true;
        return 0.0f;
    }
    QueryPerformanceCounter(&now);
    double dt = (clk->freq.QuadPart > 0)
        ? static_cast<double>(now.QuadPart - clk->last.QuadPart) / static_cast<double>(clk->freq.QuadPart)
        : 0.0;
    clk->last = now;
    if (!allowAdvance) return 0.0f;
    return static_cast<float>(std::clamp(dt, 0.0, 0.05));
}

bool __cdecl ExtractCubeWorldPose(
    const uint8_t* cube, float outCenter[3], float outRot[3][3], float* outHalf
) {
    if (cube == nullptr) return false;
    const uint8_t* model = *reinterpret_cast<const uint8_t* const*>(cube + 0x1fc);
    if (model == nullptr) model = *reinterpret_cast<const uint8_t* const*>(cube + 0x1f4);
    if (model == nullptr) return false;

    const float* mat = nullptr;
    const uint8_t* root = *reinterpret_cast<const uint8_t* const*>(model + 0x00);
    if (root != nullptr) {
        uint32_t nodeIdx = *reinterpret_cast<const uint32_t*>(root + 0x19c);
        const uint8_t* begin = *reinterpret_cast<const uint8_t* const*>(model + 0x94);
        const uint8_t* end   = *reinterpret_cast<const uint8_t* const*>(model + 0x98);
        if (begin != nullptr && end > begin) {
            size_t count = static_cast<size_t>(end - begin) / 64u;
            if (nodeIdx < count) {
                mat = reinterpret_cast<const float*>(begin + static_cast<size_t>(nodeIdx) * 64u);
            }
        }
    }
    if (mat == nullptr) {
        mat = reinterpret_cast<const float*>(model + 0x00);
    }

    outCenter[0] = mat[12];
    outCenter[1] = mat[13];
    outCenter[2] = mat[14];

    float len0 = std::sqrt(mat[0] * mat[0] + mat[1] * mat[1] + mat[2] * mat[2]);
    float len1 = std::sqrt(mat[4] * mat[4] + mat[5] * mat[5] + mat[6] * mat[6]);
    float len2 = std::sqrt(mat[8] * mat[8] + mat[9] * mat[9] + mat[10] * mat[10]);
    if (len0 < 1e-4f || len1 < 1e-4f || len2 < 1e-4f) return false;

    if (outRot != nullptr) {
        outRot[0][0] = mat[0] / len0; outRot[0][1] = mat[1] / len0; outRot[0][2] = mat[2] / len0;
        outRot[1][0] = mat[4] / len1; outRot[1][1] = mat[5] / len1; outRot[1][2] = mat[6] / len1;
        outRot[2][0] = mat[8] / len2; outRot[2][1] = mat[9] / len2; outRot[2][2] = mat[10] / len2;
    }
    if (outHalf != nullptr) {
        float avgScale = (len0 + len1 + len2) / 3.0f;
        *outHalf = std::clamp(avgScale * 0.5f, 2.0f, 30.0f);
    }
    return true;
}

float __cdecl ComputePcOverlapAlpha(const float posA[3], const float posB[3]) {
    if (posA == nullptr || posB == nullptr) return 1.0f;
    float dx = posA[0] - posB[0];
    float dy = posA[1] - posB[1];
    float dz = posA[2] - posB[2];
    float dist = std::sqrt(dx * dx + dy * dy + dz * dz);
    return std::clamp((dist - 15.0f) / 15.0f, 0.0f, 1.0f);
}

float __cdecl ComputeMobileOverlapFactor(
    const float otherPos[3], float otherHalf,
    const float playerPos[3], float playerHalf
) {
    if (otherPos == nullptr || playerPos == nullptr) return 1.0f;

    // Distance-driven 3x3x3 dissolve (zero time lag):
    //   dist >= 60 (2 tiles) -> 1.0 (fully solid)
    //   15 < dist < 60       -> smoothstep(0..1) (~0.26 at 1 tile, outer shell peaks near 1.25 tiles)
    //   dist <= 15 (0.5 tile)-> 0.0 (fully dissolved, matching PC full-vanish radius)
    // Smoothly blends back to 1.0 across different floor elevations (> 1 tile vertical separation)
    // without flickering during flat-floor roll arcs (~6.21 units peak for standard cubes).
    float dx = playerPos[0] - otherPos[0];
    float dy = playerPos[1] - otherPos[1];
    float dz = playerPos[2] - otherPos[2];
    float dist = std::sqrt(dx * dx + dy * dy + dz * dz);

    float tDist = std::clamp((dist - 15.0f) / 45.0f, 0.0f, 1.0f);
    float sDist = tDist * tDist * (3.0f - 2.0f * tDist);

    float botDiff   = std::fabs((otherPos[1] - otherHalf) - (playerPos[1] - playerHalf));
    float elevLow   = (std::max)(otherHalf, playerHalf) * 0.45f + 2.5f; // 9.25 for normal cubes (> 6.21 roll arc)
    float elevHigh  = elevLow + 13.0f;                                  // 22.25 for normal cubes (< 23.79 1-tile step)
    float tElev     = std::clamp((botDiff - elevLow) / (elevHigh - elevLow), 0.0f, 1.0f);
    float elevBlend = tElev * tElev * (3.0f - 2.0f * tElev);

    return std::clamp(sDist + (1.0f - sDist) * elevBlend, 0.0f, 1.0f);
}

void __cdecl RenderMobileOverlapCube(
    void* d3dDev,
    const float center[3], const float rot[3][3], float half,
    float dissolveFactor,
    bool useDarkCubeThemeShading,
    float baseR, float baseG, float baseB
) {
    if (d3dDev == nullptr || center == nullptr || rot == nullptr || half <= 0.1f) return;
    auto* dev = static_cast<IDirect3DDevice9*>(d3dDev);

    D3DMATRIX view{}, proj{};
    if (FAILED(dev->GetTransform(D3DTS_VIEW, &view))) return;
    if (FAILED(dev->GetTransform(D3DTS_PROJECTION, &proj))) return;

    const CustomThemeSettings eff = GetEffectiveTheme();
    uint8_t themeIdx = 0u;
    uint8_t* lvl = GetLevel();
    if (lvl != nullptr) themeIdx = lvl[0x6c] & 3u;

    OverlapLiveLighting liveLit{};
    if (useDarkCubeThemeShading) {
        uint8_t* ws = *reinterpret_cast<uint8_t**>(0x5f9064);
        uint8_t* darkCube = (ws != nullptr) ? *reinterpret_cast<uint8_t**>(ws + 0x38) : nullptr;
        uint8_t* mat = (darkCube != nullptr) ? *reinterpret_cast<uint8_t**>(darkCube + 0x204) : nullptr;
        if (mat != nullptr) {
            if ((*reinterpret_cast<const uint32_t*>(mat + 0x08) & 0x40u) != 0u) {
                reinterpret_cast<void(__thiscall*)(void*)>(0x4370b0)(mat);
                *reinterpret_cast<uint32_t*>(mat + 0x08) &= ~0x40u;
            }
            liveLit = CaptureLiveD3DLighting(dev, mat);
        }
    }

    float s = std::clamp(dissolveFactor, 0.0f, 1.0f);
    float a = 0.1f + 0.9f * s;

    // Smoothly ramp the corner/edge/face alpha differentiation (w2/3) over s in [0.78, 1.0]
    // so crossing s = 0.999 transitions continuously from 100% opaque to the 3x3x3 gradient.
    float tGrad = std::clamp((1.0f - s) / 0.22f, 0.0f, 1.0f);
    tGrad = tGrad * tGrad * (3.0f - 2.0f * tGrad);

    static std::vector<OverlapVert> s_verts;
    s_verts.clear();
    if (s_verts.capacity() < 27u * 18u) s_verts.reserve(27u * 18u);

    PreparedOverlapCubeBasis basis{};
    PrepareOverlapCubeBasis(
        &basis, rot, view, proj,
        useDarkCubeThemeShading, liveLit.valid ? &liveLit : nullptr,
        eff.darkCube, themeIdx, baseR, baseG, baseB
    );

    // 1. 3x3x3 grid of 26 non-center mini-cubes back-to-front (Android EDGE EX 0x2ccd4c..0x2ccf68)
    float cellStep = (2.0f * half) / 3.0f;
    float miniHalf = (half / 3.0f) * s;
    if (miniHalf > 0.05f) {
        struct MiniCell {
            float pos[3];
            float alpha;
            float depth;
        };
        MiniCell cells[26]{};
        int cellCnt = 0;

        // RH view +Z (column 2) points toward the camera; smaller dot = farther from camera (draw first)
        float vx = view._13, vy = view._23, vz = view._33;

        for (int ix = 0; ix < 3; ++ix) {
            int dx = ix - 1;
            for (int iy = 0; iy < 3; ++iy) {
                int dy = iy - 1;
                for (int iz = 0; iz < 3; ++iz) {
                    int dz = iz - 1;
                    int w2 = dx * dx + dy * dy + dz * dz;
                    if (w2 == 0) continue; // center (1,1,1) is hollow (alpha == 0)

                    float off[3]{};
                    OverlapTransformRot3(
                        rot,
                        static_cast<float>(dx) * cellStep,
                        static_cast<float>(dy) * cellStep,
                        static_cast<float>(dz) * cellStep,
                        off
                    );
                    MiniCell& mc = cells[cellCnt++];
                    mc.pos[0] = center[0] + off[0];
                    mc.pos[1] = center[1] + off[1];
                    mc.pos[2] = center[2] + off[2];
                    float baseWeight = static_cast<float>(w2) / 3.0f;
                    float weight = 1.0f + (baseWeight - 1.0f) * tGrad;
                    mc.alpha  = std::clamp(a * weight, 0.0f, 1.0f);
                    mc.depth  = mc.pos[0] * vx + mc.pos[1] * vy + mc.pos[2] * vz;
                }
            }
        }

        std::sort(cells, cells + cellCnt, [](const MiniCell& l, const MiniCell& r) {
            return l.depth < r.depth;
        });

        for (int i = 0; i < cellCnt; ++i) {
            EmitOverlapCubeVertsPrepared(s_verts, basis, cells[i].pos, miniHalf, cells[i].alpha);
        }
    }

    // 2. Translucent full-size outer shell drawn AFTER mini-cubes so they sit cleanly inside it (a < 0.7)
    if (a < 0.7f) {
        float tShell = (a > 0.6f) ? ((a - 0.6f) / 0.1f) : ((0.6f - a) / 0.5f);
        float shellAlpha = (1.0f - std::clamp(tShell, 0.0f, 1.0f)) * 0.5f;
        if (shellAlpha > 0.005f) {
            EmitOverlapCubeVertsPrepared(s_verts, basis, center, half * 1.0015f, shellAlpha);
        }
    }

    if (s_verts.size() < 3u) return;

    SavedOverlapD3DState saved(dev);
    dev->DrawPrimitiveUP(
        D3DPT_TRIANGLELIST,
        static_cast<UINT>(s_verts.size() / 3u),
        s_verts.data(),
        sizeof(OverlapVert)
    );
}

void __cdecl RenderCubeStencilShadowVolume(
    void* d3dDev,
    const float center[3], const float rot[3][3], float half,
    float alphaScale
) {
    if (d3dDev == nullptr || center == nullptr || rot == nullptr) return;
    if (*reinterpret_cast<const uint8_t*>(0x5f9ed2) == 0u) return; // engine shadows disabled
    if (half <= 0.1f || alphaScale <= 0.005f) return;

    auto* dev = static_cast<IDirect3DDevice9*>(d3dDev);

    // ShadowMgr::render (0x4e9520 -> 0x405de0(2) -> 0x405910(0,2)) uses multiplicative blending
    // (D3DBLEND_ZERO, D3DBLEND_SRCCOLOR) with vertex colors baked into cube_idle_shadow.eso /
    // prism_shadow.eso: 0xffa8a8a8 (168/255 ~= 0.659) near the cube, Gouraud-fading vertically
    // to 0xffffffff (white = 1.0x = invisible) around 2.45 tiles below center.
    float tAlpha = std::clamp(alphaScale, 0.0f, 1.0f);
    int cFull = std::clamp(static_cast<int>(std::lround(255.0f + (168.0f - 255.0f) * tAlpha)), 0, 255);
    if (cFull >= 255) return;
    const D3DCOLOR colFull = D3DCOLOR_ARGB(255, cFull, cFull, cFull);
    const D3DCOLOR colNone = D3DCOLOR_ARGB(255, 255, 255, 255);

    struct FaceDef {
        float n[3];
        float v[4][3];
        int   nb[4]; // adjacent face across edge v[e] -> v[(e+1)%4]
    };
    const float h = half * 0.998f; // matches cube_idle_shadow.eso +/-0.499 inset
    const FaceDef kFaces[6] = {
        {{ 1.f,  0.f,  0.f}, {{ h, -h,  h}, { h, -h, -h}, { h,  h, -h}, { h,  h,  h}}, {3, 5, 2, 4}},
        {{-1.f,  0.f,  0.f}, {{-h, -h, -h}, {-h, -h,  h}, {-h,  h,  h}, {-h,  h, -h}}, {3, 4, 2, 5}},
        {{ 0.f,  1.f,  0.f}, {{-h,  h,  h}, { h,  h,  h}, { h,  h, -h}, {-h,  h, -h}}, {4, 0, 5, 1}},
        {{ 0.f, -1.f,  0.f}, {{-h, -h, -h}, { h, -h, -h}, { h, -h,  h}, {-h, -h,  h}}, {5, 0, 4, 1}},
        {{ 0.f,  0.f,  1.f}, {{-h, -h,  h}, { h, -h,  h}, { h,  h,  h}, {-h,  h,  h}}, {3, 0, 2, 1}},
        {{ 0.f,  0.f, -1.f}, {{ h, -h, -h}, {-h, -h, -h}, {-h,  h, -h}, { h,  h, -h}}, {3, 1, 2, 0}},
    };

    float wv[6][4][3]{};
    bool  lit[6]{};
    for (int f = 0; f < 6; ++f) {
        float wn[3]{};
        OverlapTransformRot3(rot, kFaces[f].n[0], kFaces[f].n[1], kFaces[f].n[2], wn);
        lit[f] = (wn[1] > 1e-4f);
        for (int i = 0; i < 4; ++i) {
            float rv[3]{};
            OverlapTransformRot3(rot, kFaces[f].v[i][0], kFaces[f].v[i][1], kFaces[f].v[i][2], rv);
            wv[f][i][0] = center[0] + rv[0];
            wv[f][i][1] = center[1] + rv[1];
            wv[f][i][2] = center[2] + rv[2];
        }
    }

    // Match cube_idle_shadow.eso vertical height falloff (scale = 2*half = 30.0 for normal cube):
    //   cube surface .. -0.90*scale -> full shadow (0xffa8a8a8; 0.90 > sqrt(3)/2 so always below all 8 corners)
    //   -0.90*scale  .. -2.45*scale -> smooth Gouraud fade to 0xffffffff (invisible)
    //   -2.45*scale  .. -2.98*scale -> closed watertight bottom cap at 0xffffffff
    const float scale     = 2.0f * half;
    const float yShoulder = center[1] - 0.90f * scale;
    const float yFadeEnd  = center[1] - 2.45f * scale;
    const float yBot      = center[1] - 2.98f * scale;

    OverlapVert verts[192]{};
    int vc = 0;
    auto pushTri = [&](
        const float a[3], D3DCOLOR ca,
        const float b[3], D3DCOLOR cb,
        const float c[3], D3DCOLOR cc
    ) {
        if (vc + 3 > 192) return;
        verts[vc++] = {a[0], a[1], a[2], ca};
        verts[vc++] = {b[0], b[1], b[2], cb};
        verts[vc++] = {c[0], c[1], c[2], cc};
    };

    for (int f = 0; f < 6; ++f) {
        if (lit[f]) {
            // Top cap at cube surface
            pushTri(wv[f][0], colFull, wv[f][1], colFull, wv[f][2], colFull);
            pushTri(wv[f][0], colFull, wv[f][2], colFull, wv[f][3], colFull);
            // Extrude silhouette edges straight down (-Y) across the 3 vertical rings
            for (int e = 0; e < 4; ++e) {
                if (lit[kFaces[f].nb[e]]) continue;
                const float* a = wv[f][e];
                const float* b = wv[f][(e + 1) & 3];
                float aS[3] = {a[0], yShoulder, a[2]};
                float bS[3] = {b[0], yShoulder, b[2]};
                float aF[3] = {a[0], yFadeEnd,  a[2]};
                float bF[3] = {b[0], yFadeEnd,  b[2]};
                float aB[3] = {a[0], yBot,      a[2]};
                float bB[3] = {b[0], yBot,      b[2]};
                pushTri(a,  colFull, aS, colFull, bS, colFull);
                pushTri(a,  colFull, bS, colFull, b,  colFull);
                pushTri(aS, colFull, aF, colNone, bF, colNone);
                pushTri(aS, colFull, bF, colNone, bS, colFull);
                pushTri(aF, colNone, aB, colNone, bB, colNone);
                pushTri(aF, colNone, bB, colNone, bF, colNone);
            }
        } else {
            // Flat watertight bottom cap projected straight onto y = yBot
            float b0[3] = {wv[f][0][0], yBot, wv[f][0][2]};
            float b1[3] = {wv[f][1][0], yBot, wv[f][1][2]};
            float b2[3] = {wv[f][2][0], yBot, wv[f][2][2]};
            float b3[3] = {wv[f][3][0], yBot, wv[f][3][2]};
            pushTri(b0, colNone, b1, colNone, b2, colNone);
            pushTri(b0, colNone, b2, colNone, b3, colNone);
        }
    }

    if (vc < 3) return;

    SavedStencilShadowD3DState saved(dev);
    dev->Clear(0, nullptr, D3DCLEAR_STENCIL, 0, 1.0f, 0x80u);

    // Pass 1: Carmack's Reverse (Z-fail two-sided stencil mark, matching ShadowMgr::render 0x4ee160)
    dev->SetRenderState(D3DRS_COLORWRITEENABLE, 0u);
    dev->SetRenderState(D3DRS_ZENABLE, D3DZB_TRUE);
    dev->SetRenderState(D3DRS_ZWRITEENABLE, FALSE);
    dev->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE);
    dev->SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE);
    dev->SetRenderState(D3DRS_STENCILENABLE, TRUE);
    dev->SetRenderState(D3DRS_TWOSIDEDSTENCILMODE, TRUE);
    dev->SetRenderState(D3DRS_STENCILFUNC, D3DCMP_ALWAYS);
    dev->SetRenderState(D3DRS_CCW_STENCILFUNC, D3DCMP_ALWAYS);
    dev->SetRenderState(D3DRS_STENCILREF, 0u);
    dev->SetRenderState(D3DRS_STENCILMASK, 0xffu);
    dev->SetRenderState(D3DRS_STENCILWRITEMASK, 0xffu);
    dev->SetRenderState(D3DRS_STENCILFAIL, D3DSTENCILOP_KEEP);
    dev->SetRenderState(D3DRS_STENCILZFAIL, D3DSTENCILOP_INCR);
    dev->SetRenderState(D3DRS_STENCILPASS, D3DSTENCILOP_KEEP);
    dev->SetRenderState(D3DRS_CCW_STENCILFAIL, D3DSTENCILOP_KEEP);
    dev->SetRenderState(D3DRS_CCW_STENCILZFAIL, D3DSTENCILOP_DECR);
    dev->SetRenderState(D3DRS_CCW_STENCILPASS, D3DSTENCILOP_KEEP);
    dev->DrawPrimitiveUP(D3DPT_TRIANGLELIST, static_cast<UINT>(vc / 3), verts, sizeof(OverlapVert));

    // Pass 2: Multiplicative shadow darkening once per shadowed pixel (matching ShadowMgr::render 0x405de0(2) + 0x4ee280)
    dev->SetRenderState(D3DRS_COLORWRITEENABLE, 0x0Fu);
    dev->SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);
    dev->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_ZERO);
    dev->SetRenderState(D3DRS_DESTBLEND, D3DBLEND_SRCCOLOR);
    dev->SetRenderState(D3DRS_TWOSIDEDSTENCILMODE, FALSE);
    dev->SetRenderState(D3DRS_STENCILREF, 0x80u);
    dev->SetRenderState(D3DRS_STENCILFUNC, D3DCMP_NOTEQUAL);
    dev->SetRenderState(D3DRS_STENCILFAIL, D3DSTENCILOP_KEEP);
    dev->SetRenderState(D3DRS_STENCILZFAIL, D3DSTENCILOP_KEEP);
    dev->SetRenderState(D3DRS_STENCILPASS, D3DSTENCILOP_REPLACE);
    dev->DrawPrimitiveUP(D3DPT_TRIANGLELIST, static_cast<UINT>(vc / 3), verts, sizeof(OverlapVert));
}

void __cdecl ResetDarkCubeOverlapState() {
    g_darkShadowEnqueuedByEngine = false;
}

static void BeginDarkCubeLight(ScopedThemeLight& guard, const CustomThemeSettings& eff, bool isSolid) {
    uint8_t style = isSolid ? eff.darkCube : eff.hintGhost;
    if (style == 0u) {
        if (eff.playerCube != 0u) {
            guard.BeginRestorePc();
        }
    } else if (style == 1u) {
        if (isSolid) {
            uint8_t themeIdx = 0;
            uint8_t* lvl = GetLevel();
            if (lvl != nullptr) themeIdx = lvl[0x6c] & 3u;
            if (themeIdx < 2u) {
                guard.BeginSingle({0.35895f, 0.35895f, 0.35895f, 1.0f}, {-0.24874f, -0.88303f, -0.39798f});
            } else {
                guard.BeginSingle({0.24639f, 0.24639f, 0.24639f, 1.0f}, {-0.19931f, -0.92407f, -0.32614f});
            }
        } else {
            guard.BeginWorldStyle(1u);
        }
    } else {
        if (isSolid) {
            guard.BeginWorldStyle(2u);
        } else {
            guard.BeginSingle({1.0f, 1.0f, 1.0f, 1.0f}, {0.0f, -0.8819171f, -0.4714045f});
        }
    }
}

static void __cdecl Hook_ShadowMgrRender() {
    reinterpret_cast<void(__cdecl*)()>(0x4e9520)();
    bool engineDrewDarkShadow = g_darkShadowEnqueuedByEngine;
    g_darkShadowEnqueuedByEngine = false;

    uint8_t* ws = *reinterpret_cast<uint8_t**>(0x5f9064);
    uint8_t* renderer = *reinterpret_cast<uint8_t**>(0x5f8770);
    if (ws == nullptr || ws[0x2120] == 0u || renderer == nullptr) return;
    IDirect3DDevice9* dev = *reinterpret_cast<IDirect3DDevice9**>(renderer + 0xcc);
    if (dev == nullptr) return;

    // 1. Custom faded / live-preview stencil shadow for the Solid Dark Cube
    bool darkActive = (ws[0x48] != 0u) && (ws[0x50] != 0u || *reinterpret_cast<const int32_t*>(ws + 0x68) > 0);
    if (darkActive && !engineDrewDarkShadow) {
        const uint8_t* darkCube   = *reinterpret_cast<const uint8_t* const*>(ws + 0x38);
        const uint8_t* playerCube = *reinterpret_cast<const uint8_t* const*>(ws + 0x34);
        float darkCenter[3]{}, darkRot[3][3]{}, darkHalf = 15.0f;
        float playerCenter[3]{}, playerHalf = 15.0f;
        if (ExtractCubeWorldPose(darkCube, darkCenter, darkRot, &darkHalf) &&
            ExtractCubeWorldPose(playerCube, playerCenter, nullptr, &playerHalf)) {
            uint8_t overlapMode = GetEffectiveTheme().overlapEffect;
            float shadowAlpha = 1.0f;
            if (overlapMode == 0u) {
                shadowAlpha = ComputePcOverlapAlpha(playerCenter, darkCenter);
            } else if (overlapMode == 1u) {
                shadowAlpha = ComputeMobileOverlapFactor(darkCenter, darkHalf, playerCenter, playerHalf);
            }
            if (shadowAlpha > 0.005f) {
                RenderCubeStencilShadowVolume(dev, darkCenter, darkRot, darkHalf, shadowAlpha);
            }
        }
    }

    // 2. Player-identical stencil shadows for active Solid Ghost Cubes
    RenderSolidGhostShadowsIfActive(dev, ws);
}

static void __fastcall Hook_DarkCubeRender(void* cube) {
    using OrigFn = void(__thiscall*)(void*);
    MotionBlurEntityScope mbScope(cube, true, true);
    const CustomThemeSettings eff = GetEffectiveTheme();
    uint8_t* ws = *reinterpret_cast<uint8_t**>(0x5f9064);
    bool inPreview = IsGraphicsPreviewActive();
    uint8_t overlapMode = eff.overlapEffect;

    auto* darkBytes = static_cast<uint8_t*>(cube);
    uint8_t* mat = (darkBytes != nullptr) ? *reinterpret_cast<uint8_t**>(darkBytes + 0x204) : nullptr;
    const uint8_t* playerCube = (ws != nullptr) ? *reinterpret_cast<const uint8_t* const*>(ws + 0x34) : nullptr;

    float darkCenter[3]{}, darkRot[3][3]{}, darkHalf = 15.0f;
    float playerCenter[3]{}, playerHalf = 15.0f;
    bool havePoses = (playerCube != nullptr && darkBytes != nullptr &&
                      ExtractCubeWorldPose(darkBytes, darkCenter, darkRot, &darkHalf) &&
                      ExtractCubeWorldPose(playerCube, playerCenter, nullptr, &playerHalf));

    auto drawSolidModel = [&](bool customShadow) {
        ScopedThemeLight darkLight;
        BeginDarkCubeLight(darkLight, eff, true);
        if (customShadow && darkBytes != nullptr) {
            // Skip static shadow enqueue; Hook_ShadowMgrRender draws the live/faded stencil shadow
            void* mdl = *reinterpret_cast<void**>(darkBytes + 0x1fc);
            if (mdl != nullptr) {
                reinterpret_cast<void(__thiscall*)(void*, int)>(0x421460)(mdl, 0);
            }
            *reinterpret_cast<uint32_t*>(darkBytes + 0x16c) = 0u;
            g_darkShadowEnqueuedByEngine = false;
        } else {
            reinterpret_cast<OrigFn>(0x48c630)(cube);
            g_darkShadowEnqueuedByEngine = true;
        }
    };

    if (havePoses) {
        if (overlapMode == 0u) {
            // PC linear alpha fade (dist <= 15 -> 0, 15..30 -> linear, >= 30 -> 255)
            float af = ComputePcOverlapAlpha(playerCenter, darkCenter);
            uint8_t aByte = static_cast<uint8_t>(std::clamp(static_cast<int>(std::lround(af * 255.0f)), 0, 255));
            if (mat != nullptr) {
                mat[0x3f] = aByte;
                mat[0x43] = aByte;
                *reinterpret_cast<uint32_t*>(mat + 0x08) |= 0x40u;
            }
            drawSolidModel(inPreview || af < 0.995f);
            return;
        }
        if (overlapMode == 1u) {
            // Mobile 3x3x3 mini-cube dissolve + translucent shell (directly distance-driven)
            float dissolve = ComputeMobileOverlapFactor(darkCenter, darkHalf, playerCenter, playerHalf);
            if (mat != nullptr) {
                mat[0x3f] = 255u;
                mat[0x43] = 255u;
                *reinterpret_cast<uint32_t*>(mat + 0x08) |= 0x40u;
            }
            if (dissolve < 0.999f) {
                uint8_t* renderer = *reinterpret_cast<uint8_t**>(0x5f8770);
                IDirect3DDevice9* dev = (renderer != nullptr)
                    ? *reinterpret_cast<IDirect3DDevice9**>(renderer + 0xcc)
                    : nullptr;
                if (dev != nullptr) {
                    if (dissolve > 0.004f) {
                        ScopedThemeLight darkLight;
                        BeginDarkCubeLight(darkLight, eff, true);
                        RenderMobileOverlapCube(dev, darkCenter, darkRot, darkHalf, dissolve, true, 0.0f, 0.0f, 0.0f);
                    }
                    MotionBlur_RecordCubeProxyDraw(dev, darkBytes, dissolve > 0.25f);
                }
                g_darkShadowEnqueuedByEngine = false;
                *reinterpret_cast<uint32_t*>(darkBytes + 0x16c) = 0u;
                return;
            }
            drawSolidModel(inPreview);
            return;
        }
        // Java (overlapMode == 2): always 100% opaque (depth bias applied in Hook_GhostCubeTransparents)
        if (mat != nullptr) {
            mat[0x3f] = 255u;
            mat[0x43] = 255u;
            *reinterpret_cast<uint32_t*>(mat + 0x08) |= 0x40u;
        }
    }

    drawSolidModel(inPreview);
}

struct ScopedPlayerCubeDistort {
    explicit ScopedPlayerCubeDistort(void* cube) { BeginPlayerCubeDistortion(cube); }
    ~ScopedPlayerCubeDistort() { EndCubeDistortion(); }
};

struct ScopedGhostCubeDistort {
    bool active = false;
    explicit ScopedGhostCubeDistort(void* ws, bool enable) : active(enable) {
        if (active) BeginGhostCubeDistortion(ws);
    }
    ~ScopedGhostCubeDistort() {
        if (active) EndCubeDistortion();
    }
};

struct ScopedCustomHintGhost {
    bool active = false;
    explicit ScopedCustomHintGhost(const uint8_t* ws, uint8_t style) : active(style == 1u || style == 2u) {
        if (active) BeginCustomHintGhostOverride(ws, style);
    }
    ~ScopedCustomHintGhost() {
        if (active) EndCustomHintGhostOverride();
    }
};

static void __fastcall Hook_GhostCubeTransparents(void* renderer) {
    using OrigFn = void(__thiscall*)(void*);
    const CustomThemeSettings eff = GetEffectiveTheme();
    uint8_t* ws = *reinterpret_cast<uint8_t**>(0x5f9064);
    bool isGhostDarkCube = (ws != nullptr && ws[0x48] == 0);
    bool isSolidDarkCube = (ws != nullptr && ws[0x48] != 0);
    ScopedThemeLight darkLight;
    if (isSolidDarkCube) {
        BeginDarkCubeLight(darkLight, eff, true);
    } else if (isGhostDarkCube && eff.hintGhost == 0u) {
        BeginDarkCubeLight(darkLight, eff, false);
    }
    bool usePcDistort = isGhostDarkCube && (eff.hintGhost == 0u);
    ScopedGhostCubeDistort ghostDistort(ws, usePcDistort);
    ScopedCustomHintGhost  customGhost(ws, isGhostDarkCube ? eff.hintGhost : 0u);
    IDirect3DDevice9* dev = nullptr;
    DWORD savedDepthBias = 0;
    bool applyJavaBias = (isSolidDarkCube && eff.overlapEffect == 2u && renderer != nullptr);
    if (applyJavaBias) {
        dev = *reinterpret_cast<IDirect3DDevice9* const*>(static_cast<const uint8_t*>(renderer) + 0xcc);
        if (dev != nullptr) {
            dev->GetRenderState(D3DRS_DEPTHBIAS, &savedDepthBias);
            float biasF = -2.0e-5f;
            DWORD biasDw = 0;
            std::memcpy(&biasDw, &biasF, sizeof(biasDw));
            dev->SetRenderState(D3DRS_DEPTHBIAS, biasDw);
        }
    }
    reinterpret_cast<OrigFn>(0x407410)(renderer);
    if (dev != nullptr) {
        dev->SetRenderState(D3DRS_DEPTHBIAS, savedDepthBias);
    }
}

static void __fastcall Hook_HintGhostRender(void* cube) {
    using OrigFn = void(__thiscall*)(void*);
    const CustomThemeSettings eff = GetEffectiveTheme();
    uint8_t* ws = *reinterpret_cast<uint8_t**>(0x5f9064);

    static const uint8_t* s_pcGhostWs = nullptr;
    static uint32_t s_pcGhostLastFrame = 0;
    static uint8_t s_pcGhostPrevA = 0;
    static uint8_t s_pcGhostCurA = 0;
    static bool s_pcGhostHasPrev = false;

    if (eff.hintGhost == 0u && cube != nullptr && ws != nullptr) {
        uint8_t* mat = *reinterpret_cast<uint8_t**>(static_cast<uint8_t*>(cube) + 0x204);
        if (mat != nullptr) {
            uint32_t wsFrame = *reinterpret_cast<const uint32_t*>(ws + 0x04);
            if (ws != s_pcGhostWs || wsFrame < s_pcGhostLastFrame) {
                s_pcGhostHasPrev = false;
            }
            if (wsFrame != s_pcGhostLastFrame || !s_pcGhostHasPrev) {
                uint8_t freshA = mat[0x3f];
                s_pcGhostPrevA = s_pcGhostHasPrev ? s_pcGhostCurA : freshA;
                s_pcGhostCurA = freshA;
                s_pcGhostHasPrev = true;
                s_pcGhostLastFrame = wsFrame;
                s_pcGhostWs = ws;
            }
            const uint8_t* sm = GetScreenMgr();
            uint32_t state = (sm != nullptr) ? *reinterpret_cast<const uint32_t*>(sm + 0x50) : 0u;
            if (state != 0x12u || IsGraphicsPreviewActive()) {
                uint8_t smoothA = s_pcGhostCurA;
                if (state == 0x11u) {
                    float a = std::clamp(g_uiAlpha, 0.0f, 1.0f);
                    smoothA = static_cast<uint8_t>(std::clamp(
                        static_cast<int>(std::lround(
                            static_cast<float>(s_pcGhostPrevA) +
                            static_cast<float>(static_cast<int>(s_pcGhostCurA) - static_cast<int>(s_pcGhostPrevA)) * a
                        )),
                        0, 255
                    ));
                }
                mat[0x3f] = smoothA;
                mat[0x43] = smoothA;
                *reinterpret_cast<uint32_t*>(mat + 0x08) |= 0x40u;
            }
        }
    } else if (ws == nullptr) {
        s_pcGhostWs = nullptr;
        s_pcGhostHasPrev = false;
    }

    ScopedThemeLight darkLight;
    if (eff.hintGhost == 0u) {
        BeginDarkCubeLight(darkLight, eff, false);
    }
    bool usePcDistort = (eff.hintGhost == 0u);
    ScopedGhostCubeDistort ghostDistort(ws, usePcDistort);
    ScopedCustomHintGhost  customGhost(ws, eff.hintGhost);
    reinterpret_cast<OrigFn>(0x48c670)(cube);
}

static int32_t g_curMatCubeType = 0;

static uint8_t GetEffectiveCubeMatStyle() {
    const CustomThemeSettings eff = GetEffectiveTheme();
    if (g_curMatCubeType == 0) return eff.playerCube;
    const uint8_t* ws = *reinterpret_cast<const uint8_t* const*>(0x5f9064);
    if (ws != nullptr && ws[0x48] == 0) {
        return eff.hintGhost;
    }
    return eff.darkCube;
}

static bool IsPcHintGhostWithJavaPlayerCube() {
    if (g_curMatCubeType != 1) return false;
    const uint8_t* ws = *reinterpret_cast<const uint8_t* const*>(0x5f9064);
    if (ws == nullptr || ws[0x48] != 0) return false;
    const CustomThemeSettings eff = GetEffectiveTheme();
    return (eff.hintGhost == 0u && eff.playerCube == 2u);
}

static void* __cdecl Hook_ComputeCubeDiffuse(
    uint8_t* out, const uint8_t* baseColor,
    int multR, int multG, int multB,
    int addR, int addG, int addB
) {
    uint8_t style = GetEffectiveCubeMatStyle();
    if (style == 2u) {
        constexpr float kInvDenom = 1.0f / (2.0f * 0.8819171f);
        for (int c = 0; c < 3; ++c) {
            int v = static_cast<int>(std::lround(static_cast<float>(g_javaCubeDeltaTopRight[c]) * kInvDenom));
            out[c] = static_cast<uint8_t>(std::clamp(v, 0, 255));
        }
        out[3] = baseColor[3];
        return out;
    }
    uint8_t cleanBase[4]{};
    if (baseColor != nullptr && IsPcHintGhostWithJavaPlayerCube()) {
        cleanBase[0] = static_cast<uint8_t>((g_rawCubePal15 >> 16) & 0xffu);
        cleanBase[1] = static_cast<uint8_t>((g_rawCubePal15 >> 8) & 0xffu);
        cleanBase[2] = static_cast<uint8_t>(g_rawCubePal15 & 0xffu);
        cleanBase[3] = baseColor[3];
        baseColor = cleanBase;
    }
    using OrigFn = void*(__cdecl*)(uint8_t*, const uint8_t*, int, int, int, int, int, int);
    return reinterpret_cast<OrigFn>(0x490e30)(out, baseColor, multR, multG, multB, addR, addG, addB);
}

static void __declspec(naked) Hook_ComputeCubeDiffuse_Naked() {
    __asm {
        mov eax, dword ptr [esi]
        mov g_curMatCubeType, eax
        jmp Hook_ComputeCubeDiffuse
    }
}

static void* __cdecl Hook_ComputeCubeMatColor(
    uint8_t* out, const uint8_t* baseColor,
    int multR, int multG, int multB,
    int addR, int addG, int addB
) {
    uint8_t style = GetEffectiveCubeMatStyle();
    if (style != 0u) {
        int targetScale = (style == 2u) ? 254 : 255;
        auto scaleMult = [targetScale](int m) -> int {
            if (m <= 0) return 0;
            return (std::min)(255, (m * targetScale + 111) / 223);
        };
        multR = scaleMult(multR);
        multG = scaleMult(multG);
        multB = scaleMult(multB);
    }
    uint8_t cleanBase[4]{};
    if (baseColor != nullptr && IsPcHintGhostWithJavaPlayerCube()) {
        cleanBase[0] = static_cast<uint8_t>((g_rawCubePal15 >> 16) & 0xffu);
        cleanBase[1] = static_cast<uint8_t>((g_rawCubePal15 >> 8) & 0xffu);
        cleanBase[2] = static_cast<uint8_t>(g_rawCubePal15 & 0xffu);
        cleanBase[3] = baseColor[3];
        baseColor = cleanBase;
    }
    using OrigFn = void*(__cdecl*)(uint8_t*, const uint8_t*, int, int, int, int, int, int);
    return reinterpret_cast<OrigFn>(0x490e30)(out, baseColor, multR, multG, multB, addR, addG, addB);
}

static void __declspec(naked) Hook_ComputeCubeMatColor_Naked() {
    __asm {
        mov eax, dword ptr [esi]
        mov g_curMatCubeType, eax
        jmp Hook_ComputeCubeMatColor
    }
}

struct CubeMatColors {
    uint8_t amb[4]{};
    uint8_t diff[4]{};
    uint8_t emi[4]{};
    bool    valid = false;
};

static bool          s_pauseCubeActive     = false;
static double        s_pauseCubeTickAcc    = 0.0;
static uint8_t       s_pauseCubeLastStyle  = 0;
static uint8_t       s_pauseGhostLastStyle = 0;
static CubeMatColors s_pausePlayerPrev{};
static CubeMatColors s_pausePlayerCur{};
static CubeMatColors s_pauseGhostPrev{};
static CubeMatColors s_pauseGhostCur{};

static void SeedCubeMatColorsFromCube(const uint8_t* cube, CubeMatColors* out) {
    if (cube == nullptr) {
        out->valid = false;
        return;
    }
    const uint8_t* mat = *reinterpret_cast<const uint8_t* const*>(cube + 0x204);
    if (mat == nullptr) {
        out->valid = false;
        return;
    }
    std::memcpy(out->amb,  mat + 0x3c, 4);
    std::memcpy(out->diff, mat + 0x40, 4);
    std::memcpy(out->emi,  mat + 0x48, 4);
    out->valid = true;
}

static void ComputeCubeMaterialColors(
    const uint8_t* ws, const uint8_t* cube, bool isHintGhost, uint32_t visTickForGhost, CubeMatColors* out
) {
    if (ws == nullptr || cube == nullptr || out == nullptr) {
        if (out != nullptr) out->valid = false;
        return;
    }
    uint32_t pal15 = *reinterpret_cast<const uint32_t*>(0x5f914c);
    uint8_t baseColor[4] = {
        static_cast<uint8_t>((pal15 >> 16) & 0xffu),
        static_cast<uint8_t>((pal15 >> 8) & 0xffu),
        static_cast<uint8_t>(pal15 & 0xffu),
        0xffu
    };

    if (!isHintGhost) {
        float flashT = *reinterpret_cast<const float*>(cube + 0x2a8);
        if (flashT > 0.0f) {
            uint8_t flashCol[4] = {
                *reinterpret_cast<const uint8_t*>(0x5e3de4),
                *reinterpret_cast<const uint8_t*>(0x5e3de5),
                *reinterpret_cast<const uint8_t*>(0x5e3de6),
                0xffu
            };
            uint8_t tmp[4]{};
            reinterpret_cast<void*(__cdecl*)(uint8_t*, const uint8_t*, const uint8_t*, float)>(0x490ce0)(
                tmp, baseColor, flashCol, flashT
            );
            std::memcpy(baseColor, tmp, 4);
        }
    } else {
        uint32_t m = visTickForGhost % 10u;
        int32_t b = (m < 5u)
            ? static_cast<int32_t>(5u * (50u + m))
            : static_cast<int32_t>(5u * (60u - m));
        if (ws[0x50] != 0u) {
            int32_t fadeIn = *reinterpret_cast<const int32_t*>(ws + 0x64);
            if (fadeIn > 0) {
                b = (((6 - fadeIn) * 4096 / 6) * 250) >> 12;
            }
        } else {
            int32_t fadeOut = *reinterpret_cast<const int32_t*>(ws + 0x68);
            if (fadeOut > 0) {
                b = ((fadeOut * 4096 / 5) * 250) >> 12;
            }
        }
        baseColor[3] = static_cast<uint8_t>(std::clamp(b / 2, 0, 255));
    }

    void** cfgPtr = reinterpret_cast<void**(__cdecl*)()>(0x4764c0)();
    void* cfg = (cfgPtr != nullptr) ? *cfgPtr : nullptr;
    if (cfg == nullptr) {
        out->valid = false;
        return;
    }
    auto cfgInt = reinterpret_cast<int(__thiscall*)(void*, int)>(0x4408f0);

    g_curMatCubeType = isHintGhost ? 1 : 0;
    Hook_ComputeCubeDiffuse(
        out->diff, baseColor,
        cfgInt(cfg, *reinterpret_cast<const int*>(cube + 0x1c4)),
        cfgInt(cfg, *reinterpret_cast<const int*>(cube + 0x1c8)),
        cfgInt(cfg, *reinterpret_cast<const int*>(cube + 0x1cc)),
        cfgInt(cfg, *reinterpret_cast<const int*>(cube + 0x1d0)),
        cfgInt(cfg, *reinterpret_cast<const int*>(cube + 0x1d4)),
        cfgInt(cfg, *reinterpret_cast<const int*>(cube + 0x1d8))
    );
    Hook_ComputeCubeMatColor(
        out->amb, baseColor,
        cfgInt(cfg, *reinterpret_cast<const int*>(cube + 0x1dc)),
        cfgInt(cfg, *reinterpret_cast<const int*>(cube + 0x1e0)),
        cfgInt(cfg, *reinterpret_cast<const int*>(cube + 0x1e4)),
        cfgInt(cfg, *reinterpret_cast<const int*>(cube + 0x1e8)),
        cfgInt(cfg, *reinterpret_cast<const int*>(cube + 0x1ec)),
        cfgInt(cfg, *reinterpret_cast<const int*>(cube + 0x1f0))
    );
    out->emi[0] = *reinterpret_cast<const uint8_t*>(0x5f88e0);
    out->emi[1] = *reinterpret_cast<const uint8_t*>(0x5f88e1);
    out->emi[2] = *reinterpret_cast<const uint8_t*>(0x5f88e2);
    out->emi[3] = 0xffu;
    out->valid = true;
}

static void WriteLerpedCubeMat(
    uint8_t* cube, const CubeMatColors& prev, const CubeMatColors& cur, float frac
) {
    if (cube == nullptr || !cur.valid) return;
    uint8_t* mat = *reinterpret_cast<uint8_t**>(cube + 0x204);
    if (mat == nullptr) return;
    const CubeMatColors& p = prev.valid ? prev : cur;
    float f = std::clamp(frac, 0.0f, 1.0f);
    auto lerp4 = [f](const uint8_t a[4], const uint8_t b[4], uint8_t out[4]) {
        for (int i = 0; i < 4; ++i) {
            int v = static_cast<int>(std::lround(
                static_cast<float>(a[i]) + static_cast<float>(static_cast<int>(b[i]) - static_cast<int>(a[i])) * f
            ));
            out[i] = static_cast<uint8_t>(std::clamp(v, 0, 255));
        }
    };
    lerp4(p.amb,  cur.amb,  mat + 0x3c);
    lerp4(p.diff, cur.diff, mat + 0x40);
    lerp4(p.emi,  cur.emi,  mat + 0x48);
    *reinterpret_cast<uint32_t*>(mat + 0x08) |= 0x40u;
}

static void __fastcall Hook_StartLevelResetPlayerCube(
    void* cube, void* /*edx*/, const int32_t* gridPos, uint8_t isLevelStart
) {
    reinterpret_cast<void(__thiscall*)(void*, const int32_t*, uint8_t)>(0x48dc30)(cube, gridPos, isLevelStart);
    OnPbGhostLevelStart();
    ResetCheckpointNotifState();
    ResetDarkCubeOverlapState();

    uint8_t* ws  = GetWorldScreen();
    uint8_t* lvl = GetLevel();
    if (ws == nullptr || lvl == nullptr || cube == nullptr) return;

    // Pre-compute g_cubePalette (0x5f9110..0x5f914f), g_rawCubePal15, and g_javaCubeDeltaTopRight
    // for the new level's theme without advancing g_cubePalettePhase (0x5f9104) so Tick 0 reads
    // the real initial player cube color instead of 0x00000000 (dark cube) or a stale level color.
    int theme = *reinterpret_cast<const int*>(lvl + 0x6c);
    uint32_t savedPhase = *reinterpret_cast<const uint32_t*>(0x5f9104);
    Hook_ComputeCubePalette(theme);
    *reinterpret_cast<uint32_t*>(0x5f9104) = savedPhase;

    // Seed the computed initial diffuse/ambient/emissive into all 3 LevelInterpState buffers
    // (cubes[0] at +0x0c: +0x35 diffuse, +0x39 ambient, +0x3d emissive) and directly onto
    // playerCube->material ([cube+0x204]: +0x3c ambient, +0x40 diffuse, +0x48 emissive, +0x08 |= 0x40)
    // so Frame 0 and Tick 0/1 interpolation never blend from uninitialized white or black.
    CubeMatColors initCol{};
    ComputeCubeMaterialColors(ws, static_cast<const uint8_t*>(cube), false, 0u, &initCol);
    if (!initCol.valid) return;

    uint8_t* const* interpBufs = reinterpret_cast<uint8_t* const*>(lvl + 0xa8);
    for (int i = 0; i < 3; ++i) {
        uint8_t* state = interpBufs[i];
        if (state == nullptr) continue;
        uint8_t* cubeInterp = state + 0x0c;
        std::memcpy(cubeInterp + 0x35, initCol.diff, 4);
        std::memcpy(cubeInterp + 0x39, initCol.amb,  4);
        std::memcpy(cubeInterp + 0x3d, initCol.emi,  4);
    }

    uint8_t* mat = *reinterpret_cast<uint8_t**>(static_cast<uint8_t*>(cube) + 0x204);
    if (mat != nullptr) {
        std::memcpy(mat + 0x3c, initCol.amb,  4);
        std::memcpy(mat + 0x40, initCol.diff, 4);
        std::memcpy(mat + 0x48, initCol.emi,  4);
        *reinterpret_cast<uint32_t*>(mat + 0x08) |= 0x40u;
    }
}

} // namespace

namespace edgemod {

void __cdecl ResetPausedLevelVisualsState() {
    s_pauseCubeActive = false;
    s_pauseCubeTickAcc = 0.0;
    s_pausePlayerPrev.valid = false;
    s_pausePlayerCur.valid = false;
    s_pauseGhostPrev.valid = false;
    s_pauseGhostCur.valid = false;
}

void __cdecl UpdatePausedLevelVisuals(uint8_t* ws, float dt, bool wsFrozen) {
    if (ws == nullptr) return;
    uint8_t* lvl = GetLevel();

    // 1. Keep PC finish platform, shrinker, and all-theme prism spinning animations running
    if (lvl != nullptr) {
        auto modelUpdate = reinterpret_cast<void(__thiscall*)(void*)>(0x421590);
        uint8_t* fin = *reinterpret_cast<uint8_t**>(lvl + 0x0);
        if (fin != nullptr) {
            void* finModel = *reinterpret_cast<void**>(fin + 0xc);
            if (finModel != nullptr) modelUpdate(finModel);
        }

        int32_t shrinkerCount = *reinterpret_cast<const int32_t*>(lvl + 0x50);
        uint8_t** shrinkers = *reinterpret_cast<uint8_t***>(lvl + 0x54);
        if (shrinkers != nullptr && shrinkerCount > 0) {
            for (int32_t i = 0; i < shrinkerCount; ++i) {
                uint8_t* sh = shrinkers[i];
                if (sh != nullptr && sh[0x10] != 0u) {
                    void* shModel = *reinterpret_cast<void**>(sh + 0x18);
                    if (shModel != nullptr) modelUpdate(shModel);
                }
            }
        }

        int32_t prismCount = *reinterpret_cast<const int32_t*>(lvl + 0x30);
        uint8_t** prisms = *reinterpret_cast<uint8_t***>(lvl + 0x34);
        if (prisms != nullptr && prismCount > 0) {
            for (int32_t i = 0; i < prismCount; ++i) {
                uint8_t* pr = prisms[i];
                if (pr != nullptr && *reinterpret_cast<void* const*>(pr + 0x24) == nullptr && pr[0x18] != 0u) {
                    void* prModel = *reinterpret_cast<void**>(pr + 0x1c);
                    void* prShadow = *reinterpret_cast<void**>(pr + 0x2c);
                    if (prModel != nullptr) modelUpdate(prModel);
                    if (prShadow != nullptr) modelUpdate(prShadow);
                }
            }
        }
    }

    // 2. Advance Player Cube & PC Hint Ghost palette/material colors smoothly at 30 Hz + sub-tick lerp
    if (!wsFrozen || lvl == nullptr) return;

    int theme = *reinterpret_cast<const int*>(lvl + 0x6c);
    uint8_t* cube0 = *reinterpret_cast<uint8_t**>(ws + 0x34);
    uint8_t* cube1 = *reinterpret_cast<uint8_t**>(ws + 0x38);
    bool hasPlayer = (cube0 != nullptr && cube0[0x171] == 0u);
    bool hasHintGhost = (cube1 != nullptr && ws[0x48] == 0u &&
                         (ws[0x50] != 0u || *reinterpret_cast<const int32_t*>(ws + 0x68) > 0));
    const CustomThemeSettings eff = GetEffectiveTheme();

    auto stepOneCubeTick = [&](uint32_t visTick, bool shiftPrev) {
        uint32_t origWsFrame = *reinterpret_cast<uint32_t*>(ws + 0x4);
        *reinterpret_cast<uint32_t*>(ws + 0x4) = visTick;
        Hook_ComputeCubePalette(theme);
        *reinterpret_cast<uint32_t*>(ws + 0x4) = origWsFrame;

        if (shiftPrev) s_pausePlayerPrev = s_pausePlayerCur;
        if (hasPlayer) {
            ComputeCubeMaterialColors(ws, cube0, false, visTick, &s_pausePlayerCur);
        } else {
            s_pausePlayerCur.valid = false;
        }

        if (shiftPrev) s_pauseGhostPrev = s_pauseGhostCur;
        if (hasHintGhost) {
            ComputeCubeMaterialColors(ws, cube1, true, visTick, &s_pauseGhostCur);
        } else {
            s_pauseGhostCur.valid = false;
        }
    };

    uint32_t baseVisTick = *reinterpret_cast<const uint32_t*>(ws + 0x4)
                         + static_cast<uint32_t>(std::floor(GetPauseExtraTicks()));

    if (!s_pauseCubeActive) {
        if (hasPlayer) SeedCubeMatColorsFromCube(cube0, &s_pausePlayerPrev);
        else s_pausePlayerPrev.valid = false;
        if (hasHintGhost) SeedCubeMatColorsFromCube(cube1, &s_pauseGhostPrev);
        else s_pauseGhostPrev.valid = false;
        stepOneCubeTick(baseVisTick, false);
        s_pauseCubeActive = true;
        s_pauseCubeTickAcc = 0.0;
    } else if (eff.playerCube != s_pauseCubeLastStyle || eff.hintGhost != s_pauseGhostLastStyle) {
        uint32_t savedPhase = *reinterpret_cast<uint32_t*>(0x5f9104);
        stepOneCubeTick(baseVisTick, false);
        *reinterpret_cast<uint32_t*>(0x5f9104) = savedPhase;
        s_pausePlayerPrev = s_pausePlayerCur;
        s_pauseGhostPrev = s_pauseGhostCur;
    }
    s_pauseCubeLastStyle = eff.playerCube;
    s_pauseGhostLastStyle = eff.hintGhost;

    s_pauseCubeTickAcc += static_cast<double>(dt) * 30.0;
    int steps = 0;
    while (s_pauseCubeTickAcc >= 1.0 && steps < 4) {
        s_pauseCubeTickAcc -= 1.0;
        stepOneCubeTick(baseVisTick, true);
        ++steps;
    }
    if (s_pauseCubeTickAcc >= 1.0) {
        s_pauseCubeTickAcc = std::fmod(s_pauseCubeTickAcc, 1.0);
    }

    float frac = static_cast<float>(std::clamp(s_pauseCubeTickAcc, 0.0, 1.0));
    if (hasPlayer) {
        WriteLerpedCubeMat(cube0, s_pausePlayerPrev, s_pausePlayerCur, frac);
    }
    if (hasHintGhost && eff.hintGhost == 0u) {
        WriteLerpedCubeMat(cube1, s_pauseGhostPrev, s_pauseGhostCur, frac);
    }
}


uint32_t __cdecl GetCleanHintGhostBaseRgb() {
    return g_rawCubePal15;
}

uint32_t __fastcall RenderPlayerCubeWithColorTheme(void* cube) {
    using OrigFn = uint32_t(__thiscall*)(void*);
    MotionBlurEntityScope mbScope(cube, true, true);
    uint32_t ret = 0;
    {
        ScopedThemeLight cubeLight;
        if (GetEffectiveTheme().playerCube == 2u) {
            cubeLight.BeginSingle({1.0f, 1.0f, 1.0f, 1.0f}, {0.0f, -0.8819171f, -0.4714045f});
        }
        ScopedPlayerCubeDistort cubeDistort(cube);
        ret = reinterpret_cast<OrigFn>(0x48c630)(cube);
    }
    return ret;
}

} // namespace edgemod

void RegisterColorThemeCubes() {
    using namespace edgemod;

    // 4. Cube::update Cube::computeMaterialColor (0x490c82, 5B)
    static const uint8_t exCubeMat[5] = {0xe8, 0xa9, 0x01, 0x00, 0x00};
    RegRelCall(0x490c82, exCubeMat, 5, 5, &Hook_ComputeCubeMatColor_Naked);


    // 16. Cube::update Diffuse computeMaterialColor (0x490bd5, 5B)
    static const uint8_t exCubeDiff[5] = {0xe8, 0x56, 0x02, 0x00, 0x00};
    RegRelCall(0x490bd5, exCubeDiff, 5, 5, &Hook_ComputeCubeDiffuse_Naked);

    // 17. WorldScreen::render Ghost Cube::render Transparents (0x47b406, 5B)
    static const uint8_t exGhostCubeTransp[5] = {0xe8, 0x05, 0xc0, 0xf8, 0xff};
    RegRelCall(0x47b406, exGhostCubeTransp, 5, 5, &Hook_GhostCubeTransparents);


    // 22. WorldScreen::render DarkCube Cube::render (0x47b3f8, 5B)
    static const uint8_t exDarkCubeRender[5] = {0xe8, 0x33, 0x12, 0x01, 0x00};
    RegRelCall(0x47b3f8, exDarkCubeRender, 5, 5, &Hook_DarkCubeRender);

    // 23. WorldScreen::render HintGhost Cube::renderGhost (0x47b3ff, 5B)
    static const uint8_t exHintGhostRender[5] = {0xe8, 0x6c, 0x12, 0x01, 0x00};
    RegRelCall(0x47b3ff, exHintGhostRender, 5, 5, &Hook_HintGhostRender);

    // 24. WorldScreen::start Cube::resetToGrid (0x47f969, 5B)
    static const uint8_t exStartResetCube[5] = {0xe8, 0xc2, 0xe2, 0x00, 0x00};
    RegRelCall(0x47f969, exStartResetCube, 5, 5, &Hook_StartLevelResetPlayerCube);

    // 25. WorldScreen::render ShadowMgr::render (0x47b36a, 5B) -> faded Dark Cube + Solid Ghost stencil shadows
    static const uint8_t exShadowMgrRender[5] = {0xe8, 0xb1, 0xe1, 0x06, 0x00};
    RegRelCall(0x47b36a, exShadowMgrRender, 5, 5, &Hook_ShadowMgrRender);
}
