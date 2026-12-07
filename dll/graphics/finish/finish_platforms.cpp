#include "graphics/finish/finish_shared.h"

namespace {

using namespace edgemod;

// ------------------------------------------------------------------
// 1. Mobile Finish Platform Renderer (0x47b283)
// ------------------------------------------------------------------
static float Hash01(uint32_t frame, int idx, uint32_t ch) {
    uint32_t h = frame * 747796405u
               + static_cast<uint32_t>(idx + 16) * 2891336453u
               + ch * 277803737u + 1u;
    h = ((h >> 16) ^ h) * 0x45d9f3bu;
    h = ((h >> 16) ^ h) * 0x45d9f3bu;
    h = (h >> 16) ^ h;
    return static_cast<float>(h % 100u) / 100.0f;
}

static float SmoothHash01(uint32_t step0, float frac, int idx, uint32_t ch) {
    float p0 = Hash01(step0 - 1u, idx, ch);
    float p1 = Hash01(step0,      idx, ch);
    float p2 = Hash01(step0 + 1u, idx, ch);
    float p3 = Hash01(step0 + 2u, idx, ch);
    float t  = std::clamp(frac, 0.0f, 1.0f);
    float t2 = t * t;
    float t3 = t2 * t;
    float v  = 0.5f * (
        (2.0f * p1)
        + (-p0 + p2) * t
        + (2.0f * p0 - 5.0f * p1 + 4.0f * p2 - p3) * t2
        + (-p0 + 3.0f * p1 - 3.0f * p2 + p3) * t3
    );
    return std::clamp(v, 0.0f, 1.0f);
}

static void __cdecl RenderMobileFinishPlatform_Impl(const uint8_t* finish) {
    if (finish == nullptr) return;
    IDirect3DDevice9* dev = GetD3DDevice();
    uint8_t* game = GetWorldScreen();
    if (dev == nullptr || game == nullptr) return;

    float t30 = GetVisualWsFrame(game);
    if (t30 < 0.0f) t30 = 0.0f;
    float tFloor = std::floor(t30);
    uint32_t frame = static_cast<uint32_t>(tFloor);
    float sub = t30 - tFloor;

    uint32_t o0 = frame % 23u;
    uint32_t o1 = (o0 + 1u) % 23u;
    uint32_t i0 = (frame + 2u) % 23u;
    uint32_t i1 = (i0 + 1u) % 23u;

    D3DCOLOR outerCol = 0xff000000u | LerpRgbU32(kMobileFinishOuter[o0], kMobileFinishOuter[o1], sub);
    D3DCOLOR innerCol = 0xff000000u | LerpRgbU32(kMobileFinishInner[i0], kMobileFinishInner[i1], sub);
    uint32_t glowRgb  = LerpRgbU32(kMobileFinishInner[o0], kMobileFinishInner[o1], sub);

    int32_t fx = *reinterpret_cast<const int32_t*>(finish + 0x0);
    int32_t fy = *reinterpret_cast<const int32_t*>(finish + 0x4);
    int32_t fz = *reinterpret_cast<const int32_t*>(finish + 0x8);

    float x0 = static_cast<float>(fx) * 30.0f;
    float x1 = x0 + 30.0f;
    float xm = x0 - 30.0f;
    float xp = x0 + 60.0f;

    float z0 = static_cast<float>(fy) * 30.0f;
    float z1 = z0 + 30.0f;
    float zm = z0 - 30.0f;
    float zp = z0 + 60.0f;

    float y = static_cast<float>(fz) * 30.0f + 0.03f;

    static std::vector<FinishVert> verts;
    verts.clear();
    if (verts.capacity() < 30u) verts.reserve(30u);
    // 4 mitered trapezoids forming the 3x3 ring (0 T-junctions) + 1 center inner quad
    EmitMiteredRingXZ(verts, x0, x1, z0, z1, xm, xp, zm, zp, y, outerCol, outerCol);
    EmitQuadXZ(verts, x0, x1, z0, z1, y, innerCol);

    ScopedD3DState guard(dev);
    dev->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE);
    dev->SetRenderState(D3DRS_ZENABLE, TRUE);
    dev->SetRenderState(D3DRS_ZWRITEENABLE, TRUE);
    dev->SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE);
    dev->DrawPrimitiveUP(D3DPT_TRIANGLELIST, 10, verts.data(), sizeof(FinishVert));

    // Mobile center shimmering/orbiting semi-transparent glow squares with C1-continuous orbit/burst & Catmull-Rom jitter
    constexpr float kPi = 3.14159265358979323846f;
    constexpr float kDeg2Rad = kPi / 180.0f;
    float phase = std::fmod(t30 * 10.0f, 500.0f);
    float easedOrbitDeg = 360.0f;
    float jitterAmp = 1.0f;
    if (phase < 360.0f) {
        float uOrbit = phase / 360.0f;
        easedOrbitDeg = 360.0f * (uOrbit - std::sin(2.0f * kPi * uOrbit) / (2.0f * kPi));
    } else {
        float uBurst = (phase - 360.0f) / 140.0f;
        float env = 0.5f * (1.0f - std::cos(2.0f * kPi * uBurst));
        jitterAmp = 1.0f + 5.0f * env;
    }

    static std::vector<FinishVert> glowVerts;
    glowVerts.clear();
    if (glowVerts.capacity() < 60u) glowVerts.reserve(60u);

    for (int idx = 0; idx < 10; ++idx) {
        float u = static_cast<float>(idx) / 10.0f;
        float tri = (u < 0.5f) ? u : (1.0f - u);
        int alpha = static_cast<int>(tri * 2.0f * 100.0f);
        if (alpha <= 0) continue;

        float angDeg = static_cast<float>(idx * 7) + easedOrbitDeg;
        float angRad = angDeg * kDeg2Rad;
        float ca = std::cos(angRad);
        float sa = std::sin(angRad);
        float offsetScale = 1.25f - 0.25f * ca;

        float pivotX = (x0 + 15.0f) + offsetScale * static_cast<float>(idx - 5)
                     + (SmoothHash01(frame, sub, idx, 0u) - 0.5f) * offsetScale;
        float pivotZ = (z0 + 15.0f) + offsetScale * static_cast<float>(idx - 5)
                     + (SmoothHash01(frame, sub, idx, 1u) - 0.5f) * offsetScale;

        float qx0 = x0 + (SmoothHash01(frame, sub, idx, 2u) - 0.5f) * jitterAmp;
        float qz1 = z1 + (SmoothHash01(frame, sub, idx, 3u) - 0.5f) * jitterAmp;
        float qx1 = x1 + (SmoothHash01(frame, sub, idx, 4u) - 0.5f) * jitterAmp;
        float qz0 = z0 + (SmoothHash01(frame, sub, idx, 5u) - 0.5f) * jitterAmp;

        float avgX = 0.5f * (qx0 + qx1);
        float avgZ = 0.5f * (qz0 + qz1);
        float dx = avgX - pivotX;
        float dz = avgZ - pivotZ;
        float shiftX = (ca * dx - sa * dz + pivotX) - avgX;
        float shiftZ = (sa * dx + ca * dz + pivotZ) - avgZ;

        float yGlow = y + 0.02f + static_cast<float>(idx) * 0.005f;
        D3DCOLOR col = (static_cast<D3DCOLOR>(alpha) << 24) | glowRgb;
        EmitQuadXZ(glowVerts, qx0 + shiftX, qx1 + shiftX, qz0 + shiftZ, qz1 + shiftZ, yGlow, col);
    }

    if (!glowVerts.empty()) {
        dev->SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);
        dev->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_SRCALPHA);
        dev->SetRenderState(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
        dev->SetRenderState(D3DRS_ZWRITEENABLE, FALSE);
        dev->DrawPrimitiveUP(
            D3DPT_TRIANGLELIST,
            static_cast<UINT>(glowVerts.size() / 3u),
            glowVerts.data(),
            sizeof(FinishVert)
        );
    }
}

// ------------------------------------------------------------------
// 1b. Java Finish Platform Renderer (galaxia.spr, 0x47b283)
// ------------------------------------------------------------------
static void __cdecl RenderJavaFinishPlatform_Impl(const uint8_t* finish) {
    if (finish == nullptr) return;
    IDirect3DDevice9* dev = GetD3DDevice();
    uint8_t* game = GetWorldScreen();
    if (dev == nullptr || game == nullptr) return;

    float t30 = GetVisualWsFrame(game);
    if (t30 < 0.0f) t30 = 0.0f;

    // Java galaxia.spr cycles 11 frames at 2 ticks * 45 ms = 90 ms/frame (2.7 PC 30 Hz ticks)
    float javaF = t30 / 2.7f;
    float javaFloor = std::floor(javaF);
    uint32_t step0 = static_cast<uint32_t>(javaFloor);
    float frac = javaF - javaFloor;

    uint32_t j0 = step0 % 11u;
    uint32_t j1 = (j0 + 1u) % 11u;

    uint32_t outerRgb = LerpRgbU32(kJavaFinishOuter[j0], kJavaFinishOuter[j1], frac);
    uint32_t innerRgb = LerpRgbU32(kJavaFinishInner[j0], kJavaFinishInner[j1], frac);
    D3DCOLOR outerCol = 0xff000000u | outerRgb;

    int32_t fx = *reinterpret_cast<const int32_t*>(finish + 0x0);
    int32_t fy = *reinterpret_cast<const int32_t*>(finish + 0x4);
    int32_t fz = *reinterpret_cast<const int32_t*>(finish + 0x8);

    float x0 = static_cast<float>(fx) * 30.0f;
    float x1 = x0 + 30.0f;
    float xm = x0 - 30.0f;
    float xp = x0 + 60.0f;

    float z0 = static_cast<float>(fy) * 30.0f;
    float z1 = z0 + 30.0f;
    float zm = z0 - 30.0f;
    float zp = z0 + 60.0f;

    float y = static_cast<float>(fz) * 30.0f + 0.03f;

    static std::vector<FinishVert> outerVerts;
    outerVerts.clear();
    if (outerVerts.capacity() < 6u) outerVerts.reserve(6u);
    EmitQuadXZ(outerVerts, xm, xp, zm, zp, y, outerCol);

    ScopedD3DState guard(dev);
    dev->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE);
    dev->SetRenderState(D3DRS_ZENABLE, TRUE);
    dev->SetRenderState(D3DRS_ZWRITEENABLE, TRUE);
    dev->SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE);
    dev->DrawPrimitiveUP(D3DPT_TRIANGLELIST, 2, outerVerts.data(), sizeof(FinishVert));

    // 3-ring smoothstep feathered 1x1 center halo + 4 Catmull-Rom in-place shimmering layers
    static std::vector<FinishVert> blendVerts;
    blendVerts.clear();
    if (blendVerts.capacity() < 78u * 5u) blendVerts.reserve(78u * 5u);
    EmitFeatheredQuadXZ(
        blendVerts,
        x0 + 2.0f, x1 - 2.0f, z0 + 2.0f, z1 - 2.0f,
        5.5f, 5.5f,
        y + 0.015f, innerRgb, 255
    );

    for (int idx = 0; idx < 4; ++idx) {
        float dx0 = (SmoothHash01(step0, frac, idx, 0u) - 0.5f) * 4.4f;
        float dx1 = (SmoothHash01(step0, frac, idx, 1u) - 0.5f) * 4.4f;
        float dz0 = (SmoothHash01(step0, frac, idx, 2u) - 0.5f) * 4.4f;
        float dz1 = (SmoothHash01(step0, frac, idx, 3u) - 0.5f) * 4.4f;
        EmitFeatheredQuadXZ(
            blendVerts,
            x0 + dx0, x1 + dx1, z0 + dz0, z1 + dz1,
            2.5f, 2.5f,
            y + 0.022f + static_cast<float>(idx) * 0.004f,
            innerRgb, 46
        );
    }

    dev->SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);
    dev->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_SRCALPHA);
    dev->SetRenderState(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
    dev->SetRenderState(D3DRS_ZWRITEENABLE, FALSE);
    dev->DrawPrimitiveUP(
        D3DPT_TRIANGLELIST,
        static_cast<UINT>(blendVerts.size() / 3u),
        blendVerts.data(),
        sizeof(FinishVert)
    );
}

static void __cdecl RenderCustomFinishPlatform_Impl(const uint8_t* finish) {
    if (g_finishPlatform == 2u) {
        RenderJavaFinishPlatform_Impl(finish);
    } else {
        RenderMobileFinishPlatform_Impl(finish);
    }
}

static void __declspec(naked) hk_finishRender() {
    __asm {
        cmp BYTE PTR g_finishPlatform, 0
        jne fr_custom
        mov eax, 0x4836e0
        jmp eax
    fr_custom:
        push ecx
        call RenderCustomFinishPlatform_Impl
        add esp, 4
        ret
    }
}


} // namespace

void RegisterFinishPlatforms() {
    using namespace edgemod;

    // 1. Finish::render call in WorldScreen::render (0x47b283, 5B)
    static const uint8_t exFinish[5] = {0xe8, 0x58, 0x84, 0x00, 0x00};
    RegRelCall(0x47b283, exFinish, 5, 5, &hk_finishRender);
}
