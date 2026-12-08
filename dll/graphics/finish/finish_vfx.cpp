#include "graphics/finish/finish_shared.h"

namespace {

using namespace edgemod;

struct WinEffectState {
    bool     active     = false;
    uint32_t startFrame = 0;
    float    centerX    = 0.0f;
    float    bottomY    = 0.0f;
    float    centerZ    = 0.0f;
    float    cubeSize   = 30.0f;
};

WinEffectState g_winFx{};

// Android CCubeCrashParticle shatter state (libcgame.so 0x1d6a10 / 0x1d6d64 / 0x1d6dcc)
constexpr int kShatterShardCount = 80; // 0x50

struct ShatterShard {
    float   x0, y0, z0;
    float   vx0, vy0, vz0;
    float   velDamp;
    float   scaleMul;
    float   rotVel;
    float   alpha0;
    float   alphaMul;
    float   v[3][3];
    uint8_t colorIdx;
};

struct ShatterEffectState {
    bool     active     = false;
    bool     isPreview  = false;
    uint32_t startFrame = 0;
    uint32_t rngSeed    = 0x12345678u;
    ShatterShard shards[kShatterShardCount]{};
};

ShatterEffectState g_shatterFx{};

inline uint32_t NextShatterRand(uint32_t* st) {
    uint32_t x = *st;
    if (x == 0u) x = 0x6d2b79f5u;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    *st = x;
    return x;
}

inline float ShatterRandFloat(uint32_t* st, float lo, float hi) {
    uint32_t r = NextShatterRand(st);
    float u = static_cast<float>(r & 0x00ffffffu) / 16777215.0f;
    return lo + (hi - lo) * u;
}

inline int ShatterRandInt(uint32_t* st, int lo, int hi) {
    if (hi <= lo) return lo;
    uint32_t span = static_cast<uint32_t>(hi - lo + 1);
    return lo + static_cast<int>(NextShatterRand(st) % span);
}

// Mobile finish platform color tables from Android EDGE-v4.0.1-full.apk (libcgame.so)

// ------------------------------------------------------------------
// 2. Win State Snapshot / Cleanup / Vanilla Suppression
// ------------------------------------------------------------------
static void SnapshotWinStart(uint8_t* game, uint8_t* cube) {
    if (game == nullptr) return;
    if (cube != nullptr && *reinterpret_cast<int32_t*>(cube) != 0) {
        return; // Ignore non-player cubes
    }
    g_winFx.active     = true;
    g_winFx.startFrame = *reinterpret_cast<uint32_t*>(game + 0x4);

    float size = 30.0f;
    if (cube != nullptr) {
        int32_t scaleInv = *reinterpret_cast<int32_t*>(cube + 0x134);
        if (scaleInv >= 0x800 && scaleInv <= 0x8000) {
            size = 122880.0f / static_cast<float>(scaleInv);
        }
    }
    g_winFx.cubeSize = size;

    uint8_t* lvl = GetLevel();
    uint8_t* fin = (lvl != nullptr) ? *reinterpret_cast<uint8_t**>(lvl) : nullptr;
    float finX = 0.0f, finY = 0.0f, finZ = 0.0f;
    bool hasFin = (fin != nullptr);
    if (hasFin) {
        finX = static_cast<float>(*reinterpret_cast<int32_t*>(fin + 0x0)) * 30.0f;
        finY = static_cast<float>(*reinterpret_cast<int32_t*>(fin + 0x4)) * 30.0f;
        finZ = static_cast<float>(*reinterpret_cast<int32_t*>(fin + 0x8)) * 30.0f;
    }

    if (cube != nullptr) {
        float px = static_cast<float>(*reinterpret_cast<int32_t*>(cube + 0x4c));
        float py = static_cast<float>(*reinterpret_cast<int32_t*>(cube + 0x50));
        float pz = static_cast<float>(*reinterpret_cast<int32_t*>(cube + 0x54));
        if (!hasFin || (px >= finX - 45.0f && px <= finX + 75.0f &&
                        py >= finY - 45.0f && py <= finY + 75.0f &&
                        pz >= finZ - 45.0f && pz <= finZ + 75.0f)) {
            g_winFx.centerX = px + size * 0.5f;
            g_winFx.bottomY = pz;
            g_winFx.centerZ = py + size * 0.5f;
            return;
        }
    }
    g_winFx.centerX = finX + 15.0f;
    g_winFx.bottomY = finZ;
    g_winFx.centerZ = finY + 15.0f;
}

static void __declspec(naked) hk_cubeOnWinGame() {
    // At 0x48e096: ecx = Game*, esi = Cube*
    __asm {
        push ecx
        push esi
        push ecx
        call SnapshotWinStart
        add esp, 8
        pop ecx
        mov eax, 0x47c200
        jmp eax
    }
}

static void __declspec(naked) hk_unloadLevelClear() {
    // At 0x47e3fc: 7B mov BYTE PTR [esi+0x2120], 0
    __asm {
        mov BYTE PTR g_winFx.active, 0
        push eax
        push ecx
        push edx
        call ResetCustomShatterEffectState
        call ResetHintGhostState
        call ResetPbGhostState
        call ResetCheckpointNotifState
        call ResetCubeDistortionState
        call ResetMinimapCache
        call ResetSpeedometerState
        call ResetColorThemeLevelCaches
        call ResetPauseVisualClock
        call ResetMotionBlurHistory
        pop edx
        pop ecx
        pop eax
        mov BYTE PTR [esi + 0x2120], 0
        mov eax, 0x47e403
        jmp eax
    }
}

static void __cdecl TriggerMobileShatterFromPos_Impl(const float* pos) {
    if (pos != nullptr) {
        TriggerMobileCubeShatter(pos[0], pos[1], pos[2], false);
    }
}

static void* __cdecl SkipParticleSpawn_Impl(void** outSharedPtr) {
    if (outSharedPtr != nullptr) {
        outSharedPtr[0] = nullptr;
        outSharedPtr[1] = nullptr;
    }
    return outSharedPtr;
}

static uint8_t __cdecl GetEffectiveCubeShatterStyle() {
    return GetEffectiveTheme().cubeShatter;
}

static void __declspec(naked) hk_spawnCubeCrushedParticle() {
    // At 0x48dfb5: replaces `call 0x4eb750` (__thiscall SPARK::spawn with 4 args -> ret 0x10)
    // Stack at entry: [esp+4]=outSp, [esp+8]=&name, [esp+0xc]=const float* pos, [esp+0x10]=0
    __asm {
        push ecx
        call GetEffectiveCubeShatterStyle
        pop ecx
        cmp al, 0
        jne ccp_custom
        mov eax, 0x4eb750
        jmp eax
    ccp_custom:
        cmp al, 1
        jne ccp_clear_ret
        push DWORD PTR [esp + 0x0c]
        call TriggerMobileShatterFromPos_Impl
        add esp, 4
    ccp_clear_ret:
        push DWORD PTR [esp + 4]
        call SkipParticleSpawn_Impl
        add esp, 4
        ret 0x10
    }
}

static void __declspec(naked) hk_hideCrushedCube() {
    // At 0x48dfe6 (8B):
    //   8B D3        mov edx, ebx
    //   33 DB        xor ebx, ebx
    //   88 5C 90 0D  mov BYTE PTR [eax+edx*4+0xd], bl
    __asm {
        mov edx, ebx
        push eax
        push edx
        call GetEffectiveCubeShatterStyle
        mov cl, al
        pop edx
        pop eax
        xor ebx, ebx
        cmp cl, 2
        je hcc_skip_hide
        mov BYTE PTR [eax + edx * 4 + 0x0d], bl
    hcc_skip_hide:
        mov eax, 0x48dfee
        jmp eax
    }
}

static void __declspec(naked) hk_spawnFinishParticle() {
    // At 0x47c2f1: replaces `call 0x4eb750` (__thiscall with 4 args -> ret 0x10)
    __asm {
        cmp BYTE PTR g_finishEffect, 0
        jne sfp_skip
        mov eax, 0x4eb750
        jmp eax
    sfp_skip:
        push DWORD PTR [esp + 4]
        call SkipParticleSpawn_Impl
        add esp, 4
        ret 0x10
    }
}

static void __declspec(naked) hk_playerCubeRender() {
    // At 0x47b37b: ecx = player Cube*, edi = Game*
    __asm {
        cmp BYTE PTR g_finishEffect, 0
        je pcr_orig
        test edi, edi
        je pcr_orig
        cmp BYTE PTR [edi + 0xb5], 0
        je pcr_orig
        mov eax, DWORD PTR [ecx + 0x16c]
        mov DWORD PTR [ecx + 0x16c], 0
        ret
    pcr_orig:
        jmp RenderPlayerCubeWithColorTheme
    }
}

// ------------------------------------------------------------------
// 3. Mobile (1) & Java (2) 3D Finish Effect Renderers (0x47b418)
// ------------------------------------------------------------------
static void GetCameraEyeFromDevice(IDirect3DDevice9* dev, float* outEye) {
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

static void EmitBoxSlabsMobile(
    std::vector<FinishVert>& out, const float eye[3],
    float cx, float cyBottom, float cz, float w, float h, float rotY,
    uint32_t baseRgb, int alpha
) {
    float hw = w * 0.5f;
    float c = std::cos(rotY);
    float s = std::sin(rotY);

    // Local corners for [-hw, +hw] x [0, h] x [-hw, +hw] rotated around Y by rotY:
    // worldX = cx + lx*c + lz*s
    // worldY = cyBottom + ly
    // worldZ = cz - lx*s + lz*c
    auto xform = [&](float lx, float ly, float lz, float p[3]) {
        p[0] = cx + lx * c + lz * s;
        p[1] = cyBottom + ly;
        p[2] = cz - lx * s + lz * c;
    };

    struct FaceDef {
        float n0[3];
        float c0[4][3];
    };
    const FaceDef faces[5] = {
        { { 0.0f,  1.0f,  0.0f}, { {-hw, h, -hw}, {+hw, h, -hw}, {+hw, h, +hw}, {-hw, h, +hw} } }, // +Y top
        { { 0.0f,  0.0f,  1.0f}, { {-hw, 0, +hw}, {+hw, 0, +hw}, {+hw, h, +hw}, {-hw, h, +hw} } }, // +Z
        { { 0.0f,  0.0f, -1.0f}, { {+hw, 0, -hw}, {-hw, 0, -hw}, {-hw, h, -hw}, {+hw, h, -hw} } }, // -Z
        { { 1.0f,  0.0f,  0.0f}, { {+hw, 0, +hw}, {+hw, 0, -hw}, {+hw, h, -hw}, {+hw, h, +hw} } }, // +X
        { {-1.0f,  0.0f,  0.0f}, { {-hw, 0, -hw}, {-hw, 0, +hw}, {-hw, h, +hw}, {-hw, h, -hw} } }, // -X
    };

    float cyMid = cyBottom + h * 0.5f;
    for (int f = 0; f < 5; ++f) {
        float nx = faces[f].n0[0] * c + faces[f].n0[2] * s;
        float ny = faces[f].n0[1];
        float nz = -faces[f].n0[0] * s + faces[f].n0[2] * c;

        float fcx = cx + nx * hw * (1.0f - std::fabs(ny));
        float fcy = (ny > 0.5f) ? (cyBottom + h) : cyMid;
        float fcz = cz + nz * hw * (1.0f - std::fabs(ny));

        float vx = eye[0] - fcx;
        float vy = eye[1] - fcy;
        float vz = eye[2] - fcz;
        if (nx * vx + ny * vy + nz * vz <= 0.0f) continue;

        // Mobile RenderAsCube (mode 7) directional light L = (0.4327311, 0.7212185, 0.5409138) * 160
        float ldot = (std::max)(0.0f, nx * 0.4327311f + ny * 0.7212185f + nz * 0.5409138f);
        int shade = static_cast<int>(ldot * 160.0f);
        D3DCOLOR col = ShadeRgb(baseRgb, shade, alpha);

        float p0[3], p1[3], p2[3], p3[3];
        xform(faces[f].c0[0][0], faces[f].c0[0][1], faces[f].c0[0][2], p0);
        xform(faces[f].c0[1][0], faces[f].c0[1][1], faces[f].c0[1][2], p1);
        xform(faces[f].c0[2][0], faces[f].c0[2][1], faces[f].c0[2][2], p2);
        xform(faces[f].c0[3][0], faces[f].c0[3][1], faces[f].c0[3][2], p3);
        EmitQuad3D(out, p0, p1, p2, p3, col);
    }
}

static void RenderMobileFinishEffect(IDirect3DDevice9* dev, uint32_t curFrame, uint32_t theme, float t) {
    if (t >= 50.0f) return;
    float s13 = t + (t * t - t) / 10.0f;
    float hHi = s13 * 0.18f + 1.0f;
    float hMul = (s13 <= 100.0f)
        ? ((1.0f - s13 / 100.0f) * (s13 * 0.05f + 1.0f) + (s13 / 100.0f) * hHi)
        : hHi;

    float widthBase = 1.0f - 0.02f * t;
    if (widthBase <= 0.0f) return;

    float alphaF = (t <= 10.0f)
        ? 1.0f
        : std::clamp((255.0f - (t - 10.0f) * (255.0f / 55.0f)) / 255.0f, 0.0f, 1.0f);
    int alpha = static_cast<int>(std::lround(alphaF * 255.0f));
    if (alpha <= 1) return;

    float nf = (std::min)(100.0f, (hMul * 0.75f + 1.0f) * 20.0f);
    int nSlabs = static_cast<int>(std::ceil(nf));
    if (nSlabs <= 0) return;

    float totalH = hMul * g_winFx.cubeSize;
    float slabH = totalH / nf;

    uint32_t cubeRgb = (*reinterpret_cast<const uint32_t*>(0x5f914c)) & 0x00ffffffu;
    if (cubeRgb == 0u) {
        const uint32_t* pal = (theme == 3u) ? kCubePaletteDark : kCubePaletteNormal;
        int off = ((curFrame & 1u) == 0u) ? -6 : -56;
        cubeRgb = static_cast<uint32_t>(ShadeRgb(pal[curFrame % 13u], off, 0)) & 0x00ffffffu;
    }

    float eye[3]{};
    GetCameraEyeFromDevice(dev, eye);

    static std::vector<FinishVert> verts;
    verts.clear();
    if (verts.capacity() < static_cast<size_t>(nSlabs) * 18u) {
        verts.reserve(static_cast<size_t>(nSlabs) * 18u);
    }

    constexpr float kDeg2Rad = 3.14159265358979323846f / 180.0f;
    float mid = 0.5f * nf;
    float shrinkLate = (t <= 10.0f) ? 0.0f : (std::min)(1.0f, (t - 10.0f) / 20.0f);
    float pinchT = (t <= 3.0f) ? 0.0f : (std::min)(1.0f, (t - 3.0f) / 20.0f);

    for (int i = 0; i < nSlabs; ++i) {
        float fi = static_cast<float>(i);
        if (fi >= nf) break;

        float frac = fi / nf;
        float s8 = frac * 100.0f;
        float angRad = ((1.0f - frac) * 500.0f + t * 15.0f) * kDeg2Rad;
        float wobble = (s8 * 0.1f) * std::cos(angRad) * (hMul / 5.0f);
        if (s13 < 40.0f) wobble *= (s13 / 40.0f);

        float midFactor = (fi <= mid)
            ? (0.5f * fi / mid)
            : (0.5f * (1.0f - (fi - mid) / mid));
        float bulge = 1.0f + (s13 * midFactor) / 100.0f;
        float wFactor = (widthBase + bulge - shrinkLate) * 0.5f;

        float yLocal = slabH * fi;
        if (yLocal < 60.0f) {
            wFactor *= (std::min)(1.0f, (yLocal / 60.0f) + (1.0f - pinchT));
        }
        if (t > 30.0f) {
            wFactor = (std::max)(0.0f, wFactor - (t - 30.0f) / 50.0f);
        }

        float w = wFactor * g_winFx.cubeSize;
        if (w <= 0.05f) continue;

        float cx = g_winFx.centerX + wobble;
        float cy = g_winFx.bottomY + yLocal;
        float cz = g_winFx.centerZ - wobble;

        float rotHi = s13 * s8 * (-0.002f);
        float rotRad = (s13 > 100.0f)
            ? rotHi
            : ((1.0f - s13 / 100.0f) * (s13 * s8 * (-0.001f)) + (s13 / 100.0f) * rotHi);

        EmitBoxSlabsMobile(verts, eye, cx, cy, cz, w, slabH * 1.03f, rotRad, cubeRgb, alpha);
    }

    if (verts.empty()) return;

    ScopedD3DState guard(dev);
    dev->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE);
    dev->SetRenderState(D3DRS_ZENABLE, TRUE);
    dev->SetRenderState(D3DRS_ZWRITEENABLE, (alpha >= 253) ? TRUE : FALSE);
    dev->SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);
    dev->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_SRCALPHA);
    dev->SetRenderState(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
    dev->DrawPrimitiveUP(D3DPT_TRIANGLELIST, static_cast<UINT>(verts.size() / 3u), verts.data(), sizeof(FinishVert));
}

static void RenderJavaFinishEffect(IDirect3DDevice9* dev, uint32_t theme, float t, double pauseTicks) {
    // Classic iOS Cube::Draw / Cube::UpdateWinner (Edge 1.0..1.62) 30 Hz animation:
    // 50-tick duration, linear width taper (4096 - 90*t), quadratic vertical stretch,
    // and 450-deg (1.25-wave) cosine horizontal sway, kept fully opaque with the
    // Java J2ME color palettes & strobe shading.
    if (t >= 50.0f) return;
    float scaleX = 1.0f - t * (90.0f / 4096.0f);
    if (scaleX <= 0.0f) return;

    float accel = t + (t * t - t) / 10.0f;
    float scaleY = 1.0f + (accel * 327.0f) / 4096.0f;

    D3DMATRIX view{};
    float rx =  0.70710678f, ry = 0.0f,        rz = -0.70710678f;
    float ux = -0.40824829f, uy = 0.81649658f, uz = -0.40824829f;
    float fx =  0.57735027f, fy = 0.57735027f, fz =  0.57735027f;
    float eye[3]{};
    bool gotView = SUCCEEDED(dev->GetTransform(D3DTS_VIEW, &view));
    if (gotView) {
        rx = view._11; ry = view._21; rz = view._31;
        ux = view._12; uy = view._22; uz = view._32;
        fx = view._13; fy = view._23; fz = view._33;
        eye[0] = -(view._11 * view._41 + view._12 * view._42 + view._13 * view._43);
        eye[1] = -(view._21 * view._41 + view._22 * view._42 + view._23 * view._43);
        eye[2] = -(view._31 * view._41 + view._32 * view._42 + view._33 * view._43);
    } else {
        GetCameraEyeFromDevice(dev, eye);
    }

    float s  = g_winFx.cubeSize;
    float cX = g_winFx.centerX;
    float cY = g_winFx.bottomY + 0.5f * s;
    float cZ = g_winFx.centerZ;

    float dist = (eye[0] - cX) * fx + (eye[1] - cY) * fy + (eye[2] - cZ) * fz;
    if (dist < 100.0f) dist = 500.0f;

    float shiftF = 0.8660254f * s;
    float perspCorr = std::clamp((dist - shiftF) / dist, 0.5f, 1.0f);

    float pX = cX + fx * shiftF;
    float pY = cY + fy * shiftF;
    float pZ = cZ + fz * shiftF;

    float h0 = (s * 1.63299316f) * perspCorr; // exact 1x cube screen height along U
    float w0 = (s * 1.41421356f) * perspCorr; // exact 1x cube screen width along R

    // Pinned bottom tip (matches cube bottom vertex at t=0, stays anchored through t=50)
    float baseX = pX - ux * (0.5f * h0);
    float baseY = pY - uy * (0.5f * h0);
    float baseZ = pZ - uz * (0.5f * h0);

    float totalH = h0 * scaleY;
    float halfWFull = 0.5f * w0 * scaleX;

    // Keep Java J2ME palettes & per-frame strobe synced to ~24 Hz Java tick cadence
    uint32_t javaTick = g_winFx.startFrame + static_cast<uint32_t>(std::floor((static_cast<double>(t) + pauseTicks) * 0.80));
    const uint32_t* pal = (theme >= 2u) ? kJavaPaletteDark : kJavaPaletteLight;
    uint32_t baseRgb = pal[javaTick % 13u];
    int strobe = ((javaTick & 1u) == 0u) ? 50 : 0;

    D3DCOLOR colTop   = ShadeRgb(baseRgb, strobe + 90, 255);
    D3DCOLOR colLeft  = ShadeRgb(baseRgb, strobe + 15, 255);
    D3DCOLOR colRight = ShadeRgb(baseRgb, strobe - 35, 255);

    constexpr int kBandSegs = 64;
    constexpr float kDeg2Rad = 3.14159265358979323846f / 180.0f;

    static std::vector<FinishVert> verts;
    verts.clear();
    if (verts.capacity() < static_cast<size_t>(kBandSegs) * 48u) {
        verts.reserve(static_cast<size_t>(kBandSegs) * 48u);
    }

    // Exact classic iOS Cube::Draw horizontal sway for 0.spr (66x79 px, 30 slices i=0..30):
    // angleDeg = 15 * (i + frame) = (1 - u) * 450 + t * 15
    // wobblePx = (GetCos(angleDeg) * (30 * u) * (scaleY_fp / 3)) >> 20 = 10 * u * scaleY * cos(...)
    // Divided by 66 px cube width => (10/66) * scaleY * u * w0, with a brief ~1.2-tick ease-in at t=0.
    float swayEaseIn = std::clamp(t / 1.2f, 0.0f, 1.0f);
    swayEaseIn = swayEaseIn * (2.0f - swayEaseIn);

    auto wobbleAt = [&](float u) -> float {
        float angRad = ((1.0f - u) * 450.0f + t * 15.0f) * kDeg2Rad;
        float amp = ((10.0f / 66.0f) * scaleY * swayEaseIn) * (u * w0);
        return std::cos(angRad) * amp;
    };
    auto makePtW = [&](float u, float wob, float xOff, float outP[3]) {
        float h = wob + xOff;
        float v = totalH * u;
        outP[0] = baseX + rx * h + ux * v;
        outP[1] = baseY + ry * h + uy * v;
        outP[2] = baseZ + rz * h + uz * v;
    };
    auto emitBandQuad = [&](float u0, float u1, float wob0, float wob1, float sL0, float sR0, float sL1, float sR1, D3DCOLOR col) {
        float span0 = std::fabs(sR0 - sL0);
        float span1 = std::fabs(sR1 - sL1);
        if (span0 < 1e-4f && span1 < 1e-4f) return;
        float pL0[3], pR0[3], pR1[3], pL1[3];
        makePtW(u0, wob0, sL0, pL0);
        makePtW(u0, wob0, sR0, pR0);
        makePtW(u1, wob1, sR1, pR1);
        makePtW(u1, wob1, sL1, pL1);
        if (span0 < 1e-4f) {
            verts.push_back({pL0[0], pL0[1], pL0[2], col});
            verts.push_back({pR1[0], pR1[1], pR1[2], col});
            verts.push_back({pL1[0], pL1[1], pL1[2], col});
        } else if (span1 < 1e-4f) {
            verts.push_back({pL0[0], pL0[1], pL0[2], col});
            verts.push_back({pR0[0], pR0[1], pR0[2], col});
            verts.push_back({pR1[0], pR1[1], pR1[2], col});
        } else {
            EmitQuad3D(verts, pL0, pR0, pR1, pL1, col);
        }
    };

    // Exact J2ME 0.spr uniform vertical stretch keeps cap proportions at 25% of total height
    constexpr float capFrac = 0.25f;
    float uA = capFrac;
    float uB = 1.0f - 2.0f * capFrac;
    float uC = 1.0f - capFrac;

    for (int seg = 0; seg < kBandSegs; ++seg) {
        float f0 = static_cast<float>(seg) / static_cast<float>(kBandSegs);
        float f1 = static_cast<float>(seg + 1) / static_cast<float>(kBandSegs);
        float u0 = uA * f0;
        float u1 = uA * f1;
        float wob0 = wobbleAt(u0), wob1 = wobbleAt(u1);
        float hw0 = halfWFull * f0;
        float hw1 = halfWFull * f1;
        emitBandQuad(u0, u1, wob0, wob1, -hw0, 0.0f, -hw1, 0.0f, colLeft);
        emitBandQuad(u0, u1, wob0, wob1, 0.0f, hw0, 0.0f, hw1, colRight);
    }
    for (int seg = 0; seg < kBandSegs; ++seg) {
        float f0 = static_cast<float>(seg) / static_cast<float>(kBandSegs);
        float f1 = static_cast<float>(seg + 1) / static_cast<float>(kBandSegs);
        float u0 = uA + (uB - uA) * f0;
        float u1 = uA + (uB - uA) * f1;
        float wob0 = wobbleAt(u0), wob1 = wobbleAt(u1);
        emitBandQuad(u0, u1, wob0, wob1, -halfWFull, 0.0f, -halfWFull, 0.0f, colLeft);
        emitBandQuad(u0, u1, wob0, wob1, 0.0f, halfWFull, 0.0f, halfWFull, colRight);
    }
    for (int seg = 0; seg < kBandSegs; ++seg) {
        float f0 = static_cast<float>(seg) / static_cast<float>(kBandSegs);
        float f1 = static_cast<float>(seg + 1) / static_cast<float>(kBandSegs);
        float u0 = uB + (uC - uB) * f0;
        float u1 = uB + (uC - uB) * f1;
        float wob0 = wobbleAt(u0), wob1 = wobbleAt(u1);
        float tw0 = halfWFull * f0;
        float tw1 = halfWFull * f1;
        emitBandQuad(u0, u1, wob0, wob1, -halfWFull, -tw0, -halfWFull, -tw1, colLeft);
        emitBandQuad(u0, u1, wob0, wob1, -tw0, tw0, -tw1, tw1, colTop);
        emitBandQuad(u0, u1, wob0, wob1, tw0, halfWFull, tw1, halfWFull, colRight);
    }
    for (int seg = 0; seg < kBandSegs; ++seg) {
        float f0 = static_cast<float>(seg) / static_cast<float>(kBandSegs);
        float f1 = static_cast<float>(seg + 1) / static_cast<float>(kBandSegs);
        float u0 = uC + (1.0f - uC) * f0;
        float u1 = uC + (1.0f - uC) * f1;
        float wob0 = wobbleAt(u0), wob1 = wobbleAt(u1);
        float tw0 = halfWFull * (1.0f - f0);
        float tw1 = halfWFull * (1.0f - f1);
        emitBandQuad(u0, u1, wob0, wob1, -tw0, tw0, -tw1, tw1, colTop);
    }

    if (verts.empty()) return;

    ScopedD3DState guard(dev);
    dev->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE);
    dev->SetRenderState(D3DRS_ZENABLE, TRUE);
    dev->SetRenderState(D3DRS_ZWRITEENABLE, TRUE);
    dev->SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE);
    dev->DrawPrimitiveUP(D3DPT_TRIANGLELIST, static_cast<UINT>(verts.size() / 3u), verts.data(), sizeof(FinishVert));
}

static void __cdecl RenderCustomFinishEffect_Impl() {
    if (g_finishEffect == 0u) return;
    uint8_t* game = GetWorldScreen();
    if (game == nullptr || game[0xb5] == 0u) return;

    IDirect3DDevice9* dev = GetD3DDevice();
    if (dev == nullptr) return;

    if (!g_winFx.active) {
        uint8_t* cube = *reinterpret_cast<uint8_t**>(game + 0x34);
        SnapshotWinStart(game, cube);
    }

    uint32_t curFrame = *reinterpret_cast<uint32_t*>(game + 0x4);
    uint32_t elapsed = (curFrame >= g_winFx.startFrame) ? (curFrame - g_winFx.startFrame) : 0u;
    float sub = IsGameplayPaused() ? 0.0f : std::clamp(g_uiAlpha, 0.0f, 1.0f);
    float t = static_cast<float>(elapsed) + sub;

    uint8_t* lvl = GetLevel();
    uint32_t theme = (lvl != nullptr) ? *reinterpret_cast<uint32_t*>(lvl + 0x6c) : 0u;

    double pauseTicks = GetPauseExtraTicks();
    if (g_finishEffect == 1u) {
        uint32_t visFrame = curFrame + static_cast<uint32_t>(std::floor(pauseTicks));
        RenderMobileFinishEffect(dev, visFrame, theme, t);
    } else if (g_finishEffect == 2u) {
        RenderJavaFinishEffect(dev, theme, t, pauseTicks);
    }
}

static void __declspec(naked) hk_renderBeforeSpark() {
    // At 0x47b418: replaces `call 0x4d0fa0` (before PostProcessor::apply at 0x47b434)
    __asm {
        pushad
        call RenderPreviewHintGhostIfActive
        call RenderPbGhostIfActive
        call RenderCustomFinishEffect_Impl
        call RenderCustomShatterEffect_Impl
        cmp BYTE PTR g_motionBlur, 0
        jne rbs_skip_et3d
        call RenderEdgeTimer3D
        call RenderCheckpointArrow3D
    rbs_skip_et3d:
        popad
        mov eax, 0x4d0fa0
        jmp eax
    }
}

} // namespace

namespace edgemod {

void __cdecl ResetCustomFinishEffectState() {
    g_winFx.active = false;
}

void __cdecl ResetCustomShatterEffectState() {
    g_shatterFx.active = false;
    g_shatterFx.isPreview = false;
}

void __cdecl TriggerMobileCubeShatter(float cx, float cy, float cz, bool isPreview) {
    uint8_t* game = GetWorldScreen();
    uint32_t curFrame = (game != nullptr) ? *reinterpret_cast<const uint32_t*>(game + 0x4) : 0u;

    g_shatterFx.active     = true;
    g_shatterFx.isPreview  = isPreview;
    g_shatterFx.startFrame = curFrame;

    uint32_t st = g_shatterFx.rngSeed ^ (curFrame * 0x9e3779b1u) ^ 0xa5a55a5au;
    if (st == 0u) st = 0x13579bdfu;
    g_shatterFx.rngSeed = NextShatterRand(&st);

    constexpr float kPi = 3.14159265358979323846f;
    for (int i = 0; i < kShatterShardCount; ++i) {
        ShatterShard& sh = g_shatterFx.shards[i];
        sh.x0 = cx;
        sh.y0 = cy;
        sh.z0 = cz;

        int r1 = ShatterRandInt(&st, 1, 50);
        float vMin = 6.0f, vMax = 7.5f, rMin = 8.0f, rMax = 28.0f;
        if (r1 < 2) {
            vMin = 7.8f;
            vMax = 9.75f;
            rMin = 40.0f;
            rMax = 50.4f;
            sh.scaleMul = 1.02f;
            sh.alpha0   = 600.0f;
            sh.alphaMul = 0.85f;
            sh.velDamp  = ShatterRandFloat(&st, 0.96f, 0.97f);
        } else {
            int r2 = ShatterRandInt(&st, 1, 50);
            vMin = 6.0f;
            vMax = (r2 < 10) ? 15.0f : 7.5f;
            rMin = 8.0f;
            rMax = 28.0f;
            sh.scaleMul = 0.96f;
            sh.alpha0   = 1.2f;
            sh.alphaMul = 0.999f;
            sh.velDamp  = 0.95f;
        }

        float dx = 0.0f, dy = 0.0f, dz = 0.0f, dLen = 0.0f;
        for (int attempt = 0; attempt < 8; ++attempt) {
            dx = ShatterRandFloat(&st, -1.0f, 1.0f);
            dy = ShatterRandFloat(&st, -1.0f, 1.0f);
            dz = ShatterRandFloat(&st, -1.0f, 1.0f);
            dLen = std::sqrt(dx * dx + dy * dy + dz * dz);
            if (dLen > 1e-4f) break;
        }
        if (dLen <= 1e-4f) {
            dx = 0.0f;
            dy = 1.0f;
            dz = 0.0f;
            dLen = 1.0f;
        }
        dx /= dLen;
        dy /= dLen;
        dz /= dLen;

        sh.vx0 = dx * ShatterRandFloat(&st, vMin, vMax);
        sh.vy0 = dy * ShatterRandFloat(&st, vMin, vMax);
        sh.vz0 = dz * ShatterRandFloat(&st, vMin, vMax);
        sh.rotVel = ShatterRandFloat(&st, -0.052360f, 0.034907f);

        float ang = ShatterRandFloat(&st, 0.0f, kPi);
        for (int k = 0; k < 3; ++k) {
            float rad = ShatterRandFloat(&st, rMin, rMax);
            sh.v[k][0] = std::cos(ang) * rad;
            sh.v[k][1] = std::sin(ang) * rad;
            sh.v[k][2] = ShatterRandFloat(&st, -rMax, rMax);
            if (k < 2) {
                ang += ShatterRandFloat(&st, 0.0f, 3.138451f);
            }
        }
        sh.colorIdx = static_cast<uint8_t>(ShatterRandInt(&st, 0, 12));
    }
}

void __cdecl RenderCustomShatterEffect_Impl() {
    if (!g_shatterFx.active) return;
    if (GetEffectiveTheme().cubeShatter != 1u) return;

    uint8_t* game = GetWorldScreen();
    if (game == nullptr || game[0x2120] == 0) {
        g_shatterFx.active = false;
        return;
    }

    if (!g_shatterFx.isPreview) {
        uint8_t* playerCube = *reinterpret_cast<uint8_t**>(game + 0x34);
        if (playerCube == nullptr || playerCube[0x171] == 0) {
            g_shatterFx.active = false;
            return;
        }
    }

    IDirect3DDevice9* dev = GetD3DDevice();
    if (dev == nullptr) return;

    uint32_t curFrame = *reinterpret_cast<const uint32_t*>(game + 0x4);
    uint32_t elapsed = (curFrame >= g_shatterFx.startFrame) ? (curFrame - g_shatterFx.startFrame) : 0u;
    float sub = (!g_shatterFx.isPreview && IsGameplayPaused()) ? 0.0f : std::clamp(g_uiAlpha, 0.0f, 1.0f);
    float t = static_cast<float>(elapsed) + sub;

    if (t > 90.0f) {
        g_shatterFx.active = false;
        return;
    }

    float previewFade = 1.0f;
    if (g_shatterFx.isPreview && t > 45.0f) {
        previewFade = std::clamp((55.0f - t) / 10.0f, 0.0f, 1.0f);
        if (previewFade <= 0.0f) return;
    }

    int cStep = static_cast<int>(std::floor(t));
    float cFrac = t - static_cast<float>(cStep);

    static std::vector<FinishVert> verts;
    verts.clear();
    if (verts.capacity() < kShatterShardCount * 3u) verts.reserve(kShatterShardCount * 3u);

    uint32_t palRgb[13]{};
    for (int ci = 0; ci < 13; ++ci) {
        palRgb[ci] = LerpRgbU32(kCubePaletteNormal[ci], kCubePaletteNormal[(ci + 1) % 13], cFrac) & 0x00ffffffu;
    }

    float lastVelDamp = -1.0f, lastPosMul = 0.0f;
    float lastScaleMul = -1.0f, lastSc = 0.0f;
    float lastAlphaMul = -1.0f, lastAlphaPow = 0.0f;

    for (int i = 0; i < kShatterShardCount; ++i) {
        const ShatterShard& sh = g_shatterFx.shards[i];

        if (sh.velDamp != lastVelDamp) {
            lastVelDamp = sh.velDamp;
            lastPosMul = (1.0f - std::pow(sh.velDamp, t)) / (1.0f - sh.velDamp);
        }
        float px = sh.x0 + sh.vx0 * lastPosMul;
        float py = sh.y0 + sh.vy0 * lastPosMul;
        float pz = sh.z0 + sh.vz0 * lastPosMul;

        if (sh.scaleMul != lastScaleMul) {
            lastScaleMul = sh.scaleMul;
            lastSc = std::pow(sh.scaleMul, t);
        }
        float sc = lastSc;
        float rot = sh.rotVel * t;
        float cr = std::cos(rot);
        float sr = std::sin(rot);

        if (sh.alphaMul != lastAlphaMul) {
            lastAlphaMul = sh.alphaMul;
            lastAlphaPow = std::pow(sh.alphaMul, t);
        }
        float aNorm = (std::min)(sh.alpha0 * lastAlphaPow, 1.0f) * previewFade;
        int alphaByte = std::clamp(static_cast<int>(std::lround(aNorm * 255.0f)), 0, 255);
        if (alphaByte <= 0) continue;

        int i0 = (static_cast<int>(sh.colorIdx) + cStep) % 13;
        D3DCOLOR col = (static_cast<D3DCOLOR>(alphaByte) << 24) | palRgb[i0];

        for (int k = 0; k < 3; ++k) {
            float vx = sh.v[k][0];
            float vy = sh.v[k][1];
            float vz = sh.v[k][2];
            float rx = vx * cr - vy * sr;
            float ry = vx * sr + vy * cr;
            verts.push_back({px + rx * sc, py + ry * sc, pz + vz * sc, col});
        }
    }

    if (verts.empty()) return;

    ScopedD3DState guard(dev);
    dev->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE);
    dev->SetRenderState(D3DRS_ZENABLE, TRUE);
    dev->SetRenderState(D3DRS_ZWRITEENABLE, FALSE);
    dev->SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);
    dev->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_SRCALPHA);
    dev->SetRenderState(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
    dev->DrawPrimitiveUP(
        D3DPT_TRIANGLELIST,
        static_cast<UINT>(verts.size() / 3u),
        verts.data(),
        sizeof(FinishVert)
    );
}

} // namespace edgemod

void RegisterFinishVfx() {
    using namespace edgemod;

    // 2. Cube::onWin -> Game::onWin call (0x48e096, 5B)
    static const uint8_t exOnWin[5] = {0xe8, 0x65, 0xe1, 0xfe, 0xff};
    RegRelCall(0x48e096, exOnWin, 5, 5, &hk_cubeOnWinGame);

    // 3. Game::unloadLevel levelLoaded=0 clear (0x47e3fc, 7B)
    static const uint8_t exUnload[7] = {0xc6, 0x86, 0x20, 0x21, 0x00, 0x00, 0x00};
    RegRelJmp(0x47e3fc, exUnload, 7, 7, &hk_unloadLevelClear, 0x90);

    // 4. Game::onWin "level_finished" particle spawn call (0x47c2f1, 5B)
    static const uint8_t exPart[5] = {0xe8, 0x5a, 0xf4, 0x06, 0x00};
    RegRelCall(0x47c2f1, exPart, 5, 5, &hk_spawnFinishParticle);

    // 5. WorldScreen::render player Cube::render call (0x47b37b, 5B)
    static const uint8_t exCubeRen[5] = {0xe8, 0xb0, 0x12, 0x01, 0x00};
    RegRelCall(0x47b37b, exCubeRen, 5, 5, &hk_playerCubeRender);

    // 6. WorldScreen::render before SPARK particles & PostProcessor::apply (0x47b418, 5B)
    static const uint8_t exSpark[5] = {0xe8, 0x83, 0x5b, 0x05, 0x00};
    RegRelCall(0x47b418, exSpark, 5, 5, &hk_renderBeforeSpark);

    // 7. Cube::checkCrushed "cube_crushed" particle spawn call (0x48dfb5, 5B)
    static const uint8_t exCubeCrushedSpark[5] = {0xe8, 0x96, 0xd7, 0x05, 0x00};
    RegRelCall(0x48dfb5, exCubeCrushedSpark, 5, 5, &hk_spawnCubeCrushedParticle);

    // 8. Cube::checkCrushed hide crushed cube model (0x48dfe6..0x48dfed, 8B)
    static const uint8_t exHideCrushed[8] = {0x8b, 0xd3, 0x33, 0xdb, 0x88, 0x5c, 0x90, 0x0d};
    RegRelJmp(0x48dfe6, exHideCrushed, 8, 8, &hk_hideCrushedCube, 0x90);
}
