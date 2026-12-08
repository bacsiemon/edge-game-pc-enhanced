#include "config/mod_state.h"
#include "hud/hud_layout.h"
#include <d3d9.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace {

using namespace edgemod;

constexpr double kArrowDurationSec = 0.50;
constexpr float  kPi               = 3.14159265358979323846f;
constexpr float  kTwoPi            = 6.28318530717958647692f;

struct ArrowVert3D {
    float    x, y, z;
    D3DCOLOR diffuse;
};
constexpr DWORD kArrowFvf = D3DFVF_XYZ | D3DFVF_DIFFUSE;

struct CheckpointArrowState {
    bool   active       = false;
    double elapsed      = 0.0;
    double lastClockSec = 0.0;
};

CheckpointArrowState g_arrow{};

static D3DCOLOR MakeCubeShadedColor(uint32_t rgb, float shade, float alphaF) {
    float r = static_cast<float>((rgb >> 16) & 0xffu);
    float g = static_cast<float>((rgb >> 8) & 0xffu);
    float b = static_cast<float>(rgb & 0xffu);
    int ri = std::clamp(static_cast<int>(std::lround(r * shade)), 0, 255);
    int gi = std::clamp(static_cast<int>(std::lround(g * shade)), 0, 255);
    int bi = std::clamp(static_cast<int>(std::lround(b * shade)), 0, 255);
    int ai = std::clamp(static_cast<int>(std::lround(alphaF * 255.0f)), 0, 255);
    return D3DCOLOR_ARGB(ai, ri, gi, bi);
}

static void GetCameraEyeFromDevice(IDirect3DDevice9* dev, float outEye[3]) {
    D3DMATRIX v{};
    if (SUCCEEDED(dev->GetTransform(D3DTS_VIEW, &v))) {
        outEye[0] = -(v._41 * v._11 + v._42 * v._12 + v._43 * v._13);
        outEye[1] = -(v._41 * v._21 + v._42 * v._22 + v._43 * v._23);
        outEye[2] = -(v._41 * v._31 + v._42 * v._32 + v._43 * v._33);
    } else {
        outEye[0] = 1000.0f;
        outEye[1] = 1000.0f;
        outEye[2] = 1000.0f;
    }
}

static bool GetInterpolatedCubePos(const uint8_t* cube, float outPos[3]) {
    if (cube == nullptr) return false;
    uint8_t* model = *reinterpret_cast<uint8_t* const*>(cube + 0x1fc);
    if (model == nullptr) {
        model = *reinterpret_cast<uint8_t* const*>(cube + 0x1f4);
    }
    if (model != nullptr) {
        reinterpret_cast<float*(__thiscall*)(uint8_t*, float*)>(0x421400)(model, outPos);
        return true;
    }
    outPos[0] = static_cast<float>(*reinterpret_cast<const int32_t*>(cube + 0x4c));
    outPos[1] = static_cast<float>(*reinterpret_cast<const int32_t*>(cube + 0x50));
    outPos[2] = static_cast<float>(*reinterpret_cast<const int32_t*>(cube + 0x54));
    return true;
}

static void __cdecl OnCheckpointReached_Impl(uint8_t* cube) {
    if (cube == nullptr || IsGraphicsPreviewActive()) return;
    uint8_t mode = g_checkpointNotif;
    if (mode == 0u) return;

    // 1 = flash, 3 = both: trigger vanilla white cube flash (Cube+0x2a8 = 1.0f)
    if (mode == 1u || mode == 3u) {
        *reinterpret_cast<float*>(cube + 0x2a8) = 1.0f;
    }

    // 2 = arrow, 3 = both: trigger 0.5-second 3D spinning cube-colored arrow above cube
    if (mode == 2u || mode == 3u) {
        double now = GetHudTimerClockSec();
        g_arrow.active       = true;
        g_arrow.elapsed      = 0.0;
        g_arrow.lastClockSec = now;
    }
}

static void __declspec(naked) hk_onCheckpointReached() {
    // At 0x489ff5 (30B) inside Cube::CheckCheckpoint (0x489f40), entered only when
    // WorldScreen::SaveCheckpoint (0x47a2a0) returned true for a newly reached checkpoint.
    // Replaces the vanilla `[Settings+0x20]` (`show_checkpoint_effect`) check and `[Cube+0x2a8] = 1.0f`.
    __asm {
        push DWORD PTR [ebp - 0x8]
        call OnCheckpointReached_Impl
        add esp, 4
        mov eax, 0x48a013
        jmp eax
    }
}

struct ArrowFaceTri {
    float p[3][3];
};

struct ArrowFace {
    ArrowFaceTri tris[2];
    int          triCount = 0;
    float        normal[3]{};
    float        centroid[3]{};
    float        distSq   = 0.0f;
};

} // namespace

namespace edgemod {

void __cdecl ResetCheckpointNotifState() {
    g_arrow.active       = false;
    g_arrow.elapsed      = 0.0;
    g_arrow.lastClockSec = 0.0;
}

bool __cdecl IsCheckpointArrowActive() {
    if (!g_arrow.active) return false;
    if (g_checkpointNotif != 2u && g_checkpointNotif != 3u) return false;
    if (IsGraphicsPreviewActive()) return false;
    return true;
}

void __cdecl RenderCheckpointArrow3D() {
    if (!g_arrow.active) return;

    if ((g_checkpointNotif != 2u && g_checkpointNotif != 3u) || IsGraphicsPreviewActive()) {
        g_arrow.active = false;
        return;
    }

    uint8_t* sm = GetScreenMgr();
    uint8_t* ws = GetWorldScreen();
    if (sm == nullptr || ws == nullptr) {
        g_arrow.active = false;
        return;
    }

    uint8_t levelLoaded = *reinterpret_cast<const uint8_t*>(ws + 0x2120);
    uint32_t state = *reinterpret_cast<const uint32_t*>(sm + 0x50);
    if (levelLoaded == 0u || (state != 0x11u && state != 0x12u)) {
        g_arrow.active = false;
        return;
    }

    double now = GetHudTimerClockSec();
    if (state == 0x11u) {
        double dt = now - g_arrow.lastClockSec;
        if (dt < 0.0) dt = 0.0;
        if (dt > 0.1) dt = 0.1;
        g_arrow.elapsed += dt;
    }
    g_arrow.lastClockSec = now;

    if (g_arrow.elapsed >= kArrowDurationSec) {
        g_arrow.active = false;
        return;
    }

    uint8_t* cube = *reinterpret_cast<uint8_t* const*>(ws + 0x34);
    uint8_t* renderer = GetRenderer();
    IDirect3DDevice9* dev = (renderer != nullptr)
        ? *reinterpret_cast<IDirect3DDevice9* const*>(renderer + 0xcc)
        : nullptr;
    if (cube == nullptr || dev == nullptr) return;

    float cubePos[3]{};
    if (!GetInterpolatedCubePos(cube, cubePos)) return;

    const bool  isNormal  = (*reinterpret_cast<const uint8_t*>(cube + 0x138) != 0);
    const float cubeHalfY = isNormal ? 15.0f : 5.0f;
    const float baseScale = isNormal ? 1.0f  : 0.62f;

    const float u = std::clamp(static_cast<float>(g_arrow.elapsed / kArrowDurationSec), 0.0f, 1.0f);

    // Pop-in, crisp hold, smooth fade-out over 0.5s
    float animScale = 1.0f;
    if (u < 0.16f) {
        float t = u / 0.16f;
        float e = 1.0f - (1.0f - t) * (1.0f - t);
        animScale = 0.35f + 0.73f * e; // 0.35 -> 1.08
    } else if (u < 0.30f) {
        float t = (u - 0.16f) / 0.14f;
        animScale = 1.08f - 0.08f * t; // 1.08 -> 1.00
    } else if (u > 0.72f) {
        float t = (u - 0.72f) / 0.28f;
        animScale = 1.00f - 0.18f * t * t; // 1.00 -> 0.82
    }

    float alphaF = 1.0f;
    if (u < 0.10f) {
        alphaF = u / 0.10f;
    } else if (u > 0.68f) {
        float t = (u - 0.68f) / 0.32f;
        alphaF = std::pow(1.0f - t, 1.4f);
    }
    if (alphaF <= 0.01f) return;

    // Gentle downward pointing drop on entry, soft lift on exit
    float dropT = std::clamp(u / 0.45f, 0.0f, 1.0f);
    float dropEase = 1.0f - (1.0f - dropT) * (1.0f - dropT);
    float entryLift = 6.0f * baseScale * (1.0f - dropEase);
    float exitLift  = (u > 0.70f) ? (3.5f * baseScale * ((u - 0.70f) / 0.30f)) : 0.0f;

    const float gapAboveCube = isNormal ? 19.0f : 11.5f;
    const float totalScale   = baseScale * animScale;

    const float cx = cubePos[0];
    const float cy = cubePos[1] + cubeHalfY + gapAboveCube + entryLift + exitLift;
    const float cz = cubePos[2];

    // Full 360-degree spin over 0.5s with energetic ease-out, starting angled toward isometric camera
    const float spinT = 0.30f * u + 0.70f * (1.0f - (1.0f - u) * (1.0f - u));
    const float yaw   = 0.25f * kPi + spinT * kTwoPi;
    const float cosY  = std::cos(yaw);
    const float sinY  = std::sin(yaw);

    auto xformPt = [&](float lx, float ly, float lz, float out[3]) {
        float sx = lx * totalScale;
        float sy = ly * totalScale;
        float sz = lz * totalScale;
        out[0] = cx + sx * cosY + sz * sinY;
        out[1] = cy + sy;
        out[2] = cz - sx * sinY + sz * cosY;
    };

    auto xformDir = [&](float nx, float ny, float nz, float out[3]) {
        out[0] = nx * cosY + nz * sinY;
        out[1] = ny;
        out[2] = -nx * sinY + nz * cosY;
    };

    // 3-vertex CCW 2D profile of a downward-pointing triangle (tip at y=0, flat top at y=15.5)
    static constexpr float kProf[3][2] = {
        {  0.0f,  0.0f }, // 0: bottom tip
        {  9.5f, 15.5f }, // 1: top right
        { -9.5f, 15.5f }, // 2: top left
    };
    static constexpr float kHalfZ = 3.2f;

    float eye[3]{};
    GetCameraEyeFromDevice(dev, eye);

    ArrowFace visibleFaces[5]{};
    int visCount = 0;

    auto tryAddFace = [&](const ArrowFace& f) {
        float vx = eye[0] - f.centroid[0];
        float vy = eye[1] - f.centroid[1];
        float vz = eye[2] - f.centroid[2];
        if (vx * f.normal[0] + vy * f.normal[1] + vz * f.normal[2] <= 0.0f) return;
        ArrowFace copy = f;
        copy.distSq = vx * vx + vy * vy + vz * vz;
        visibleFaces[visCount++] = copy;
    };

    // Front (+Z) and Back (-Z) triangle caps
    for (int cap = 0; cap < 2; ++cap) {
        const float z = (cap == 0) ? kHalfZ : -kHalfZ;
        const float nz = (cap == 0) ? 1.0f : -1.0f;
        ArrowFace f{};
        f.triCount = 1;
        xformDir(0.0f, 0.0f, nz, f.normal);
        xformPt(0.0f, 15.5f * (2.0f / 3.0f), z, f.centroid);

        for (int v = 0; v < 3; ++v) {
            xformPt(kProf[v][0], kProf[v][1], z, f.tris[0].p[v]);
        }
        tryAddFace(f);
    }

    // 3 extruded side quads around the triangle perimeter
    for (int i = 0; i < 3; ++i) {
        int j = (i + 1) % 3;
        float x0 = kProf[i][0], y0 = kProf[i][1];
        float x1 = kProf[j][0], y1 = kProf[j][1];
        float dx = x1 - x0;
        float dy = y1 - y0;
        float len = std::sqrt(dx * dx + dy * dy);
        if (len < 1e-4f) continue;

        float nx =  dy / len;
        float ny = -dx / len;

        ArrowFace f{};
        f.triCount = 2;
        xformDir(nx, ny, 0.0f, f.normal);
        xformPt(0.5f * (x0 + x1), 0.5f * (y0 + y1), 0.0f, f.centroid);

        float a[3], b[3], c[3], d[3];
        xformPt(x0, y0,  kHalfZ, a);
        xformPt(x1, y1,  kHalfZ, b);
        xformPt(x1, y1, -kHalfZ, c);
        xformPt(x0, y0, -kHalfZ, d);

        std::copy(a, a + 3, f.tris[0].p[0]);
        std::copy(b, b + 3, f.tris[0].p[1]);
        std::copy(c, c + 3, f.tris[0].p[2]);

        std::copy(a, a + 3, f.tris[1].p[0]);
        std::copy(c, c + 3, f.tris[1].p[1]);
        std::copy(d, d + 3, f.tris[1].p[2]);

        tryAddFace(f);
    }

    if (visCount == 0) return;

    // Sort front-facing faces far-to-near for artifact-free self-occlusion with ZENABLE = FALSE
    std::sort(visibleFaces, visibleFaces + visCount, [](const ArrowFace& a, const ArrowFace& b) {
        return a.distSq > b.distSq;
    });

    // Normalized isometric sun direction for crisp 3D facet contrast
    constexpr float kLx = 0.45f;
    constexpr float kLy = 0.82f;
    constexpr float kLz = 0.35f;
    const float lInv = 1.0f / std::sqrt(kLx * kLx + kLy * kLy + kLz * kLz);
    const float lx = kLx * lInv;
    const float ly = kLy * lInv;
    const float lz = kLz * lInv;

    // Match the player cube's exact live palette color cycling (PC / Mobile / Java themes)
    uint32_t cubeRgb = GetCleanHintGhostBaseRgb() & 0x00ffffffu;
    if (cubeRgb == 0u) {
        cubeRgb = (*reinterpret_cast<const uint32_t*>(0x5f914c)) & 0x00ffffffu;
    }
    if (cubeRgb == 0u) {
        cubeRgb = 0xffffffu;
    }

    ArrowVert3D verts[64]{};
    int vertCount = 0;

    for (int fi = 0; fi < visCount; ++fi) {
        const ArrowFace& f = visibleFaces[fi];
        float ndotl = f.normal[0] * lx + f.normal[1] * ly + f.normal[2] * lz;
        float shade = 0.58f + 0.50f * std::clamp(ndotl * 0.5f + 0.5f, 0.0f, 1.0f);
        D3DCOLOR col = MakeCubeShadedColor(cubeRgb, shade, alphaF);

        for (int ti = 0; ti < f.triCount; ++ti) {
            for (int vi = 0; vi < 3; ++vi) {
                verts[vertCount++] = {
                    f.tris[ti].p[vi][0],
                    f.tris[ti].p[vi][1],
                    f.tris[ti].p[vi][2],
                    col
                };
            }
        }
    }

    if (vertCount < 3) return;

    // Save & configure fixed-function D3D9 state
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

    D3DMATRIX ident{};
    ident._11 = ident._22 = ident._33 = ident._44 = 1.0f;
    dev->SetTransform(D3DTS_WORLD, &ident);
    dev->SetVertexShader(nullptr);
    dev->SetPixelShader(nullptr);
    dev->SetTexture(0, nullptr);
    dev->SetFVF(kArrowFvf);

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

    dev->DrawPrimitiveUP(D3DPT_TRIANGLELIST, static_cast<UINT>(vertCount / 3), verts, sizeof(ArrowVert3D));

    // Restore D3D9 state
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
    dev->SetVertexShader(savedVs);
    dev->SetPixelShader(savedPs);
    dev->SetTexture(0, savedTex0);
    if (savedFvf != 0) {
        dev->SetFVF(savedFvf);
    } else if (savedDecl != nullptr) {
        dev->SetVertexDeclaration(savedDecl);
    }
    if (savedDecl != nullptr) savedDecl->Release();
    if (savedTex0 != nullptr) savedTex0->Release();
    if (savedVs   != nullptr) savedVs->Release();
    if (savedPs   != nullptr) savedPs->Release();

    // Invalidate renderer bound-texture cache slot 0 if touched
    uint32_t* tcache = *reinterpret_cast<uint32_t**>(0x5f87cc);
    if (tcache != nullptr && *(reinterpret_cast<const uint8_t*>(0x5f87c9)) > 0u) {
        tcache[0] = 0u;
    }
}

} // namespace edgemod

void RegisterCheckpointNotif() {
    using namespace edgemod;
    // Cube::CheckCheckpoint (0x489f40) -> post-SaveCheckpoint branch at 0x489ff5 (30B)
    const uint8_t exCkptReached[30] = {
        0xa1, 0x58, 0x90, 0x5f, 0x00,
        0x80, 0x78, 0x20, 0x00,
        0x74, 0x13,
        0x8b, 0x4d, 0xf8,
        0xf3, 0x0f, 0x10, 0x05, 0x74, 0x7c, 0x57, 0x00,
        0xf3, 0x0f, 0x11, 0x81, 0xa8, 0x02, 0x00, 0x00
    };
    RegRelJmp(0x489ff5, exCkptReached, 30, 30, &hk_onCheckpointReached, 0x90);
}
