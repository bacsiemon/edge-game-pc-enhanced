#pragma once

#include "menus/smooth/smooth_shared.h"
#include <d3d9.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

namespace edgemod {

struct FinishVert {
    float    x, y, z;
    D3DCOLOR diffuse;
};
constexpr DWORD kFinishFvf = D3DFVF_XYZ | D3DFVF_DIFFUSE;


static const uint32_t kMobileFinishOuter[23] = {
    0xf1eafeu, 0xf6e9ffu, 0xfeedffu, 0xffedfcu, 0xffeff7u, 0xffedf2u, 0xffedeeu, 0xfff1efu,
    0xfff2e1u, 0xfffae6u, 0xffffe5u, 0xf8fddfu, 0xf4ffe1u, 0xefffe7u, 0xecffeeu, 0xeefff2u,
    0xeefff6u, 0xeafff8u, 0xeffffcu, 0xecfdffu, 0xf0f9ffu, 0xeaf2ffu, 0xececffu
};
static const uint32_t kMobileFinishInner[23] = {
    0x69ffe5u, 0x7be7f2u, 0x8ccfffu, 0xa4c5fcu, 0xbbbbfau, 0xd0b6fdu, 0xe4b1ffu, 0xf2a7f7u,
    0xffa0eeu, 0xff9dd0u, 0xff95b0u, 0xffa1a4u, 0xffad9au, 0xffc16bu, 0xffd845u, 0xedec31u,
    0xdcff1du, 0xb5ff3au, 0x8eff52u, 0x69ff77u, 0x69ff94u, 0x69ffb3u, 0x69ffccu
};

// Java J2ME finish platform color tables from galaxia.spr (11-frame cycle, 2 Java ticks = 90 ms/frame = 2.7 PC 30 Hz ticks/frame)
static const uint32_t kJavaFinishOuter[11] = {
    0xd8faffu, 0xd2ffdeu, 0xe4ffd0u, 0xfaffc1u, 0xfff7d6u, 0xffece4u,
    0xfbe3ecu, 0xfce3f8u, 0xf9e3ffu, 0xe7d8ffu, 0xdbe7fau
};
static const uint32_t kJavaFinishInner[11] = {
    0x51ff70u, 0x86ff4cu, 0xcaff06u, 0xffd771u, 0xffbfabu, 0xffafc7u,
    0xffabedu, 0xe9aeffu, 0xcdbeffu, 0xabc4ffu, 0x72dffeu
};

// Mobile / PC 13-color cube rainbow palettes (matches 0x589b50 & 0x589b84)
static const uint32_t kCubePaletteNormal[13] = {
    0xff718au, 0xff5fdeu, 0xe158ffu, 0xb86effu, 0x7d90ffu, 0x51a6ffu, 0x3fbcffu,
    0x0df78au, 0x46ff52u, 0x7dff3fu, 0xccff00u, 0xffbf3eu, 0xff9741u
};
static const uint32_t kCubePaletteDark[13] = {
    0xff3558u, 0xff27d3u, 0xd720ffu, 0xa03effu, 0x3c59ffu, 0x1a8affu, 0x23b2ffu,
    0x00ff9cu, 0x21ff46u, 0x5aff00u, 0xccff00u, 0xffbb19u, 0xff7809u
};

// J2ME Java finish effect palettes from a.java (lines 10761-10762)
static const uint32_t kJavaPaletteLight[13] = {
    0xfea9b6u, 0xfe9febu, 0xee9dfeu, 0xd3a9feu, 0xb5befeu, 0xa1cffeu, 0x96dafeu,
    0x3df89du, 0x80ff85u, 0xadff5au, 0xeef21cu, 0xffd275u, 0xffbd84u
};
static const uint32_t kJavaPaletteDark[13] = {
    0xff718au, 0xff5fdeu, 0xe158ffu, 0xb86effu, 0x7d90ffu, 0x51a6ffu, 0x3fbcffu,
    0x0df78au, 0x46ff52u, 0x7dff3fu, 0xccff00u, 0xffbf3eu, 0xff9741u
};

inline D3DCOLOR MakeArgb(int a, int r, int g, int b) {
    a = std::clamp(a, 0, 255);
    r = std::clamp(r, 0, 255);
    g = std::clamp(g, 0, 255);
    b = std::clamp(b, 0, 255);
    return D3DCOLOR_ARGB(a, r, g, b);
}

inline D3DCOLOR ShadeRgb(uint32_t rgb, int delta, int alpha) {
    int r = static_cast<int>((rgb >> 16) & 0xffu) + delta;
    int g = static_cast<int>((rgb >> 8) & 0xffu) + delta;
    int b = static_cast<int>(rgb & 0xffu) + delta;
    return MakeArgb(alpha, r, g, b);
}

inline uint32_t LerpRgbU32(uint32_t a, uint32_t b, float t) {
    t = std::clamp(t, 0.0f, 1.0f);
    int r0 = static_cast<int>((a >> 16) & 0xffu);
    int g0 = static_cast<int>((a >> 8) & 0xffu);
    int b0 = static_cast<int>(a & 0xffu);
    int r1 = static_cast<int>((b >> 16) & 0xffu);
    int g1 = static_cast<int>((b >> 8) & 0xffu);
    int b1 = static_cast<int>(b & 0xffu);
    int r = std::clamp(r0 + static_cast<int>(std::lround(static_cast<float>(r1 - r0) * t)), 0, 255);
    int g = std::clamp(g0 + static_cast<int>(std::lround(static_cast<float>(g1 - g0) * t)), 0, 255);
    int bl = std::clamp(b0 + static_cast<int>(std::lround(static_cast<float>(b1 - b0) * t)), 0, 255);
    return (static_cast<uint32_t>(r) << 16) | (static_cast<uint32_t>(g) << 8) | static_cast<uint32_t>(bl);
}

struct ScopedD3DState {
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

    explicit ScopedD3DState(IDirect3DDevice9* d) : dev(d) {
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
        dev->SetFVF(kFinishFvf);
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

    ~ScopedD3DState() {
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

static IDirect3DDevice9* GetD3DDevice() {
    uint8_t* renderer = GetRenderer();
    if (renderer == nullptr) return nullptr;
    return *reinterpret_cast<IDirect3DDevice9**>(renderer + 0xcc);
}

static bool IsGameplayPaused() {
    uint8_t* sm = GetScreenMgr();
    return (sm != nullptr && *reinterpret_cast<uint32_t*>(sm + 0x50) == 0x12u);
}

static void EmitQuadXZ(
    std::vector<FinishVert>& out, float x0, float x1, float z0, float z1, float y, D3DCOLOR col
) {
    out.push_back({x0, y, z0, col});
    out.push_back({x1, y, z0, col});
    out.push_back({x1, y, z1, col});
    out.push_back({x0, y, z0, col});
    out.push_back({x1, y, z1, col});
    out.push_back({x0, y, z1, col});
}

static void EmitQuad3D(
    std::vector<FinishVert>& out,
    const float p0[3], const float p1[3], const float p2[3], const float p3[3],
    D3DCOLOR col
) {
    out.push_back({p0[0], p0[1], p0[2], col});
    out.push_back({p1[0], p1[1], p1[2], col});
    out.push_back({p2[0], p2[1], p2[2], col});
    out.push_back({p0[0], p0[1], p0[2], col});
    out.push_back({p2[0], p2[1], p2[2], col});
    out.push_back({p3[0], p3[1], p3[2], col});
}

static void EmitMiteredRingXZ(
    std::vector<FinishVert>& out,
    float ix0, float ix1, float iz0, float iz1,
    float ox0, float ox1, float oz0, float oz1,
    float y, D3DCOLOR innerCol, D3DCOLOR outerCol
) {
    const float ox[4] = {ox0, ox1, ox1, ox0};
    const float oz[4] = {oz0, oz0, oz1, oz1};
    const float ix[4] = {ix0, ix1, ix1, ix0};
    const float iz[4] = {iz0, iz0, iz1, iz1};
    for (int s = 0; s < 4; ++s) {
        int sn = (s + 1) & 3;
        out.push_back({ox[s],  y, oz[s],  outerCol});
        out.push_back({ox[sn], y, oz[sn], outerCol});
        out.push_back({ix[sn], y, iz[sn], innerCol});
        out.push_back({ox[s],  y, oz[s],  outerCol});
        out.push_back({ix[sn], y, iz[sn], innerCol});
        out.push_back({ix[s],  y, iz[s],  innerCol});
    }
}

static void EmitFeatheredQuadXZ(
    std::vector<FinishVert>& out,
    float ix0, float ix1, float iz0, float iz1,
    float padX, float padZ,
    float y, uint32_t rgb, int peakAlpha
) {
    auto makeRingCol = [&](float r) -> D3DCOLOR {
        float w = 1.0f - (3.0f * r * r - 2.0f * r * r * r);
        int a = std::clamp(static_cast<int>(std::lround(static_cast<float>(peakAlpha) * w)), 0, 255);
        return (static_cast<D3DCOLOR>(a) << 24) | (rgb & 0x00ffffffu);
    };

    // Solid inner core
    EmitQuadXZ(out, ix0, ix1, iz0, iz1, y, makeRingCol(0.0f));

    // 3 concentric mitered smoothstep rings (0 T-junctions across rings and core)
    constexpr float kRadii[4] = {0.0f, 1.0f / 3.0f, 2.0f / 3.0f, 1.0f};
    for (int k = 0; k < 3; ++k) {
        float rA = kRadii[k];
        float rB = kRadii[k + 1];
        EmitMiteredRingXZ(
            out,
            ix0 - padX * rA, ix1 + padX * rA, iz0 - padZ * rA, iz1 + padZ * rA,
            ix0 - padX * rB, ix1 + padX * rB, iz0 - padZ * rB, iz1 + padZ * rB,
            y, makeRingCol(rA), makeRingCol(rB)
        );
    }
}


} // namespace edgemod
