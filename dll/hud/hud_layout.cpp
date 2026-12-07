#include "hud/hud_layout.h"
#include <d3d9.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

namespace edgemod {

double GetHudTimerClockSec() {
    static LARGE_INTEGER s_freq{};
    static LARGE_INTEGER s_base{};
    if (s_freq.QuadPart == 0) {
        QueryPerformanceFrequency(&s_freq);
        QueryPerformanceCounter(&s_base);
    }
    LARGE_INTEGER now{};
    QueryPerformanceCounter(&now);
    return (s_freq.QuadPart > 0)
        ? (static_cast<double>(now.QuadPart - s_base.QuadPart) / static_cast<double>(s_freq.QuadPart))
        : 0.0;
}

void FormatTicksWstr(double ticks, wchar_t* wbuf, size_t cap, EdgeWString* out) {
    if (ticks < 0.0) ticks = 0.0;
    int64_t totalSec = static_cast<int64_t>(std::floor(ticks / 22.0 + 1e-6));
    double rem = ticks - static_cast<double>(totalSec) * 22.0;
    if (rem < 0.0) rem = 0.0;
    int cs = static_cast<int>(std::floor((rem * 100.0) / 22.0 + 1e-6));
    if (cs < 0) cs = 0;
    if (cs > 99) cs = 99;
    int64_t mins = totalSec / 60;
    int64_t secs = totalSec % 60;
    const wchar_t* fmt = (g_timeFmt != 0) ? L"%lld:%02lld.%02d" : L"%lld'%02lld\"%02d";
    int n = std::swprintf(wbuf, cap, fmt, mins, secs, cs);
    if (n < 0) {
        wbuf[0] = L'\0';
        n = 0;
    }
    std::memset(out, 0, sizeof(*out));
    out->ptr = wbuf;
    out->size = static_cast<uint32_t>(n);
    out->cap = static_cast<uint32_t>(cap - 1);
}

void DrawSmoothRainbowSpriteAtFrac(
    uint8_t** sprites, uint32_t ucnt, double frameF, int w, int h, int x, int y, int alpha
) {
    if (sprites == nullptr || ucnt == 0u || w <= 0 || h <= 0 || alpha <= 0) return;
    int a = std::clamp(alpha, 0, 255);
    double fl = std::floor(frameF);
    double tD = frameF - fl;
    float t = std::clamp(static_cast<float>(tD), 0.0f, 1.0f);

    int64_t baseIdx = static_cast<int64_t>(fl);
    uint32_t cnt32 = ucnt;
    uint32_t idx0 = static_cast<uint32_t>((baseIdx % static_cast<int64_t>(cnt32) + static_cast<int64_t>(cnt32)) % static_cast<int64_t>(cnt32));
    uint32_t idx1 = (idx0 + 1u) % cnt32;

    using DrawSpriteAlphaFn = void(__thiscall*)(void*, int, int, int, int, int, int, int);
    auto drawSpriteAlpha = reinterpret_cast<DrawSpriteAlphaFn>(0x4a7e30);

    float bigA = static_cast<float>(a) / 255.0f;
    float a2f = t * bigA;
    int a2 = std::clamp(static_cast<int>(std::lrint(a2f * 255.0f)), 0, 255);
    if (a2 <= 0) {
        drawSpriteAlpha(sprites[idx0], 0, 0, w, h, x, y, a);
        return;
    }
    if (t >= 0.999f) {
        drawSpriteAlpha(sprites[idx1], 0, 0, w, h, x, y, a);
        return;
    }
    float denom = 1.0f - a2f;
    float a1f = (denom > 1e-4f) ? ((1.0f - t) * bigA / denom) : 1.0f;
    int a1 = std::clamp(static_cast<int>(std::lrint(a1f * 255.0f)), 0, 255);
    if (a1 > 0) {
        drawSpriteAlpha(sprites[idx0], 0, 0, w, h, x, y, a1);
    }
    drawSpriteAlpha(sprites[idx1], 0, 0, w, h, x, y, a2);
}

static inline D3DCOLOR RgbaToD3DColor(uint32_t rgba) {
    uint8_t r = static_cast<uint8_t>(rgba & 0xffu);
    uint8_t g = static_cast<uint8_t>((rgba >> 8) & 0xffu);
    uint8_t b = static_cast<uint8_t>((rgba >> 16) & 0xffu);
    uint8_t a = static_cast<uint8_t>((rgba >> 24) & 0xffu);
    return D3DCOLOR_ARGB(a, r, g, b);
}

void DrawBatchedHudQuads2D(const HudQuad2D* quads, size_t count) {
    if (quads == nullptr || count == 0) return;
    uint8_t* renderer = GetRenderer();
    IDirect3DDevice9* dev = (renderer != nullptr)
        ? *reinterpret_cast<IDirect3DDevice9**>(renderer + 0xcc)
        : nullptr;
    if (dev == nullptr) {
        for (size_t i = 0; i < count; ++i) {
            uint32_t c = quads[i].rgba;
            Game_DrawQuad(
                static_cast<int>(quads[i].x), static_cast<int>(quads[i].y),
                static_cast<int>(quads[i].w), static_cast<int>(quads[i].h), &c
            );
        }
        return;
    }

    struct BatchVert2D {
        float x, y, z;
        D3DCOLOR col;
    };
    static std::vector<BatchVert2D> s_verts;
    s_verts.clear();
    if (s_verts.capacity() < count * 6u) {
        s_verts.reserve(count * 6u);
    }
    for (size_t i = 0; i < count; ++i) {
        if (quads[i].w <= 0.0f || quads[i].h <= 0.0f) continue;
        float x0 = quads[i].x;
        float x1 = quads[i].x + quads[i].w;
        float y0 = -quads[i].y;
        float y1 = -(quads[i].y + quads[i].h);
        D3DCOLOR col = RgbaToD3DColor(quads[i].rgba);
        s_verts.push_back({x0, y0, 0.0f, col});
        s_verts.push_back({x1, y0, 0.0f, col});
        s_verts.push_back({x1, y1, 0.0f, col});
        s_verts.push_back({x0, y0, 0.0f, col});
        s_verts.push_back({x1, y1, 0.0f, col});
        s_verts.push_back({x0, y1, 0.0f, col});
    }
    if (s_verts.empty()) return;

    DWORD savedFvf = 0, savedLighting = 0, savedZEnable = 0, savedCull = 0;
    DWORD savedColorVert = 0, savedDiffuseSrc = 0;
    DWORD savedColorOp = 0, savedColorArg1 = 0, savedAlphaOp = 0, savedAlphaArg1 = 0;
    DWORD savedTss1Color = 0, savedTss1Alpha = 0;
    IDirect3DBaseTexture9* savedTex0 = nullptr;
    dev->GetFVF(&savedFvf);
    dev->GetRenderState(D3DRS_LIGHTING, &savedLighting);
    dev->GetRenderState(D3DRS_ZENABLE, &savedZEnable);
    dev->GetRenderState(D3DRS_CULLMODE, &savedCull);
    dev->GetRenderState(D3DRS_COLORVERTEX, &savedColorVert);
    dev->GetRenderState(D3DRS_DIFFUSEMATERIALSOURCE, &savedDiffuseSrc);
    dev->GetTextureStageState(0, D3DTSS_COLOROP, &savedColorOp);
    dev->GetTextureStageState(0, D3DTSS_COLORARG1, &savedColorArg1);
    dev->GetTextureStageState(0, D3DTSS_ALPHAOP, &savedAlphaOp);
    dev->GetTextureStageState(0, D3DTSS_ALPHAARG1, &savedAlphaArg1);
    dev->GetTextureStageState(1, D3DTSS_COLOROP, &savedTss1Color);
    dev->GetTextureStageState(1, D3DTSS_ALPHAOP, &savedTss1Alpha);
    dev->GetTexture(0, &savedTex0);

    dev->SetFVF(D3DFVF_XYZ | D3DFVF_DIFFUSE);
    if (savedTex0 != nullptr) dev->SetTexture(0, nullptr);
    dev->SetRenderState(D3DRS_LIGHTING, FALSE);
    dev->SetRenderState(D3DRS_ZENABLE, D3DZB_FALSE);
    dev->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE);
    dev->SetRenderState(D3DRS_COLORVERTEX, TRUE);
    dev->SetRenderState(D3DRS_DIFFUSEMATERIALSOURCE, D3DMCS_COLOR1);
    dev->SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_SELECTARG1);
    dev->SetTextureStageState(0, D3DTSS_COLORARG1, D3DTA_DIFFUSE);
    dev->SetTextureStageState(0, D3DTSS_ALPHAOP, D3DTOP_SELECTARG1);
    dev->SetTextureStageState(0, D3DTSS_ALPHAARG1, D3DTA_DIFFUSE);
    dev->SetTextureStageState(1, D3DTSS_COLOROP, D3DTOP_DISABLE);
    dev->SetTextureStageState(1, D3DTSS_ALPHAOP, D3DTOP_DISABLE);

    dev->DrawPrimitiveUP(
        D3DPT_TRIANGLELIST,
        static_cast<UINT>(s_verts.size() / 3u),
        s_verts.data(),
        sizeof(BatchVert2D)
    );

    if (savedTex0 != nullptr) {
        dev->SetTexture(0, savedTex0);
        savedTex0->Release();
    }
    dev->SetTextureStageState(1, D3DTSS_ALPHAOP, savedTss1Alpha);
    dev->SetTextureStageState(1, D3DTSS_COLOROP, savedTss1Color);
    dev->SetTextureStageState(0, D3DTSS_ALPHAARG1, savedAlphaArg1);
    dev->SetTextureStageState(0, D3DTSS_ALPHAOP, savedAlphaOp);
    dev->SetTextureStageState(0, D3DTSS_COLORARG1, savedColorArg1);
    dev->SetTextureStageState(0, D3DTSS_COLOROP, savedColorOp);
    dev->SetRenderState(D3DRS_DIFFUSEMATERIALSOURCE, savedDiffuseSrc);
    dev->SetRenderState(D3DRS_COLORVERTEX, savedColorVert);
    dev->SetRenderState(D3DRS_CULLMODE, savedCull);
    dev->SetRenderState(D3DRS_ZENABLE, savedZEnable);
    dev->SetRenderState(D3DRS_LIGHTING, savedLighting);
    if (savedFvf != 0) dev->SetFVF(savedFvf);
    uint32_t* tcache = *reinterpret_cast<uint32_t**>(0x5f87cc);
    if (tcache != nullptr) *tcache = 0;
}

void AppendHudPanelBgAndBorderQuads(
    HudQuad2D* out, size_t* count, size_t cap,
    int panelW, int panelH, int32_t opacityPct, uint8_t fgAlpha,
    bool drawTop, bool drawBottom, bool drawLeft, bool drawRight
) {
    if (out == nullptr || count == nullptr) return;
    auto push = [&](float x, float y, float w, float h, uint32_t rgba) {
        if (*count < cap && w > 0.0f && h > 0.0f) {
            out[(*count)++] = {x, y, w, h, rgba};
        }
    };
    double bgScale = static_cast<double>(std::clamp(opacityPct, 0, 100)) / 100.0;
    double fgScale = static_cast<double>(fgAlpha) / 255.0;
    uint8_t bgAlpha  = static_cast<uint8_t>(std::lround(255.0 * bgScale * fgScale));
    uint8_t brdAlpha = static_cast<uint8_t>(std::lround(64.0 * bgScale * fgScale));
    if (bgAlpha > 0) {
        push(0.0f, 0.0f, static_cast<float>(panelW), static_cast<float>(panelH), MakeRgba(0x21, 0x21, 0x21, bgAlpha));
    }
    if (brdAlpha > 0) {
        uint32_t borderRgba = MakeRgba(255, 255, 255, brdAlpha);
        if (drawTop)    push(0.0f, 0.0f, static_cast<float>(panelW), 1.0f, borderRgba);
        if (drawBottom) push(0.0f, static_cast<float>(panelH - 1), static_cast<float>(panelW), 1.0f, borderRgba);
        int sideY = drawTop ? 1 : 0;
        int sideH = panelH - (drawTop ? 1 : 0) - (drawBottom ? 1 : 0);
        if (sideH > 0) {
            if (drawLeft)  push(0.0f, static_cast<float>(sideY), 1.0f, static_cast<float>(sideH), borderRgba);
            if (drawRight) push(static_cast<float>(panelW - 1), static_cast<float>(sideY), 1.0f, static_cast<float>(sideH), borderRgba);
        }
    }
}

void DrawHudPanelBgAndBorder(
    int panelW, int panelH, int32_t opacityPct, uint8_t fgAlpha,
    bool drawTop, bool drawBottom, bool drawLeft, bool drawRight
) {
    HudQuad2D quads[5]{};
    size_t n = 0;
    AppendHudPanelBgAndBorderQuads(
        quads, &n, 5, panelW, panelH, opacityPct, fgAlpha, drawTop, drawBottom, drawLeft, drawRight
    );
    DrawBatchedHudQuads2D(quads, n);
}

uint8_t CalcHudShadowAlpha(int32_t shadowOpacityPct, uint8_t fgAlpha) {
    double shScale = static_cast<double>(std::clamp(shadowOpacityPct, 0, 100)) / 100.0;
    double fgScale = static_cast<double>(fgAlpha) / 255.0;
    return static_cast<uint8_t>(std::lround(255.0 * shScale * fgScale));
}

void ComputeMenuPreviewBesidePos(
    uint32_t expectedState, float panelW, float panelH, int32_t virtW, int32_t virtH,
    float* outX, float* outY
) {
    int basePt[2] = {0, 0};
    reinterpret_cast<void(__cdecl*)(int*)>(0x496030)(basePt);
    int menuW = *reinterpret_cast<const int*>(0x589ddc);
    float menuRight = static_cast<float>(basePt[0] + menuW + 6);
    float maxX = (std::max)(0.0f, static_cast<float>(virtW) - panelW);
    float maxY = (std::max)(0.0f, static_cast<float>(virtH) - panelH);
    *outX = std::clamp(menuRight + 20.0f, 0.0f, maxX);
    float targetY = (expectedState == 0x12u)
        ? static_cast<float>(4 + 0x75 + GetPauseContentShiftY())
        : 90.0f;
    float ttX = 0.0f, ttY = 0.0f, ttW = 0.0f, ttH = 0.0f;
    if (GetActiveOptionsTooltipRect(expectedState, &ttX, &ttY, &ttW, &ttH)) {
        const bool horizOverlap = (*outX < ttX + ttW + 8.0f) && ((*outX + panelW) > ttX - 8.0f);
        const bool vertOverlap  = (targetY < ttY + ttH + 10.0f) && ((targetY + panelH) > ttY - 10.0f);
        if (horizOverlap && vertOverlap) {
            targetY = ttY + ttH + 12.0f;
        }
    }
    *outY = std::clamp(targetY, 0.0f, maxY);
}

} // namespace edgemod

namespace {

using namespace edgemod;

struct MinimapHudBox {
    bool    active;
    float   vis;
    float   x;
    float   y;
    float   w;
    float   h;
    int32_t alignY;
};

static int32_t ComputeMinimapAlignedYFromSpecs(
    int32_t alignX, int32_t alignY, int32_t offX, int32_t offY,
    int32_t boxW, int32_t boxH, int32_t virtW, int32_t virtH, const HudWidgetSpec* specs
) {
    int32_t maxY = (std::max)(0, virtH - boxH);
    if (alignY == 0) {
        return std::clamp(offY, 0, maxY);
    }
    if (alignY == 2) {
        return std::clamp(virtH - boxH + offY, 0, maxY);
    }

    int32_t baseY = (virtH - boxH) / 2;
    if (g_hudAutoStack != 0 && (alignX == 0 || alignX == 2) && specs != nullptr && virtW > 0 && virtH > 0) {
        uint8_t targetPos = (alignX == 2) ? HUD_POS_CR : HUD_POS_CL;
        constexpr float kGap = 4.0f;
        float fVirtW = static_cast<float>(virtW);
        float fVirtH = static_cast<float>(virtH);
        float pxPerUnit = fVirtH / 100.0f;
        float fBoxW = static_cast<float>(boxW);
        float mmBaseX = (alignX == 2) ? (fVirtW - fBoxW) : 0.0f;
        float mmX = std::clamp(mmBaseX + static_cast<float>(offX), 0.0f, (std::max)(0.0f, fVirtW - fBoxW));
        float overlaysH = 0.0f;
        int cnt = 0;
        for (int i = 0; i < HUD_WIDGET_COUNT; ++i) {
            if (!specs[i].active || specs[i].dockBesideMenu) continue;
            uint8_t anchor = (specs[i].pos < HUD_POS_COUNT) ? specs[i].pos : HUD_POS_TL;
            if (anchor != targetPos) continue;
            float w = specs[i].w;
            float ovBaseX = (alignX == 2) ? (fVirtW - w) : 0.0f;
            float ovX = std::clamp(ovBaseX + static_cast<float>(specs[i].offX) * pxPerUnit, 0.0f, (std::max)(0.0f, fVirtW - w));
            if (ovX < mmX + fBoxW + kGap && ovX + w > mmX - kGap) {
                if (cnt > 0) overlaysH += kGap;
                overlaysH += specs[i].h;
                ++cnt;
            }
        }
        if (cnt > 0) {
            float combinedH = static_cast<float>(boxH) + kGap + overlaysH;
            if (combinedH <= fVirtH) {
                baseY = static_cast<int32_t>(std::lround((fVirtH - combinedH) * 0.5f));
            }
        }
    }

    return std::clamp(baseY + offY, 0, maxY);
}

static MinimapHudBox ComputeMinimapHudBox(
    uint8_t* sm, uint8_t* ws, int32_t virtW, int32_t virtH, uint32_t expectedState,
    const HudWidgetSpec* specs
) {
    MinimapHudBox box{false, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0};
    if (sm == nullptr) return box;

    EffectiveMinimapMetrics eff{};
    GetEffectiveMinimapMetrics(&eff);
    int32_t mmW = static_cast<int32_t>(std::lround(eff.width));
    int32_t mmH = static_cast<int32_t>(std::lround(eff.height));
    if (mmW <= 0 || mmH <= 0) return box;

    if (expectedState == 9u || expectedState == 0x12u) {
        uint8_t previewPos = 0;
        bool hoveringPosPopup = false;
        bool mmSample = false;
        bool mmDockBeside = false;
        if (!GetMinimapMenuPreview(expectedState, &previewPos, &hoveringPosPopup, &mmSample, &mmDockBeside) || mmDockBeside) {
            return box;
        }
        if (!mmSample && ws != nullptr && ws[0x2120] != 0) {
            double camAngle = reinterpret_cast<double(__thiscall*)(void*)>(0x478950)(sm + 0xa0);
            double diffDeg = *reinterpret_cast<const double*>(0x586ae0) - camAngle;
            int rot = static_cast<int>(diffDeg) / 90;
            rot &= 0x80000003;
            if (rot < 0) rot = ((rot - 1) | ~3) + 1;
            if (rot == 1 || rot == 3) {
                std::swap(mmW, mmH);
            }
        }
        int32_t alignX = 0;
        int32_t alignY = 0;
        int32_t offX   = 0;
        int32_t offY   = 0;
        ResolveMinimapPreviewAlignAndOffset(eff, previewPos, hoveringPosPopup, &alignX, &alignY, &offX, &offY);

        int32_t mmX = 0;
        if (alignX == 1) mmX = (virtW - mmW) / 2;
        else if (alignX == 2) mmX = virtW - mmW;
        mmX = std::clamp(mmX + offX, 0, (std::max)(0, virtW - mmW));

        int32_t mmY = ComputeMinimapAlignedYFromSpecs(alignX, alignY, offX, offY, mmW, mmH, virtW, virtH, specs);

        box.active = true;
        box.vis = 1.0f;
        box.x = static_cast<float>(mmX);
        box.y = static_cast<float>(mmY);
        box.w = static_cast<float>(mmW);
        box.h = static_cast<float>(mmH);
        box.alignY = alignY;
        return box;
    }

    if (!eff.enabled || ws == nullptr || ws[0x2120] == 0) return box;

    int32_t curAlpha = *reinterpret_cast<const int32_t*>(ws + 0x2108);
    float effAlpha = static_cast<float>(curAlpha);
    if (g_wsPtr == ws && g_wsTgt2108 == curAlpha && g_wsTgt2108 != g_wsPrev2108) {
        effAlpha = static_cast<float>(g_wsPrev2108)
                 + static_cast<float>(g_wsTgt2108 - g_wsPrev2108) * g_uiAlpha;
    }
    if (effAlpha <= 0.5f) return box;

    int32_t mmMaxAlpha = *reinterpret_cast<const int32_t*>(ws + 0x210c);
    if (mmMaxAlpha <= 0 || mmMaxAlpha > 255) mmMaxAlpha = 255;
    float vis = std::clamp(effAlpha / static_cast<float>(mmMaxAlpha), 0.0f, 1.0f);
    if (vis <= 0.0f) return box;

    double camAngle = reinterpret_cast<double(__thiscall*)(void*)>(0x478950)(sm + 0xa0);
    double diffDeg = *reinterpret_cast<const double*>(0x586ae0) - camAngle;
    int rot = static_cast<int>(diffDeg) / 90;
    rot &= 0x80000003;
    if (rot < 0) rot = ((rot - 1) | ~3) + 1;
    if (rot == 1 || rot == 3) {
        std::swap(mmW, mmH);
    }

    int32_t alignX = eff.alignX;
    int32_t mmX = 0;
    if (alignX == 1) mmX = (virtW - mmW) / 2;
    else if (alignX == 2) mmX = virtW - mmW;
    mmX += eff.offX;
    mmX = std::clamp(mmX, 0, (std::max)(0, virtW - mmW));

    int32_t alignY = eff.alignY;
    int32_t mmY = ComputeMinimapAlignedYFromSpecs(alignX, alignY, eff.offX, eff.offY, mmW, mmH, virtW, virtH, specs);

    box.active = true;
    box.vis = vis;
    box.x = static_cast<float>(mmX);
    box.y = static_cast<float>(mmY);
    box.w = static_cast<float>(mmW);
    box.h = static_cast<float>(mmH);
    box.alignY = alignY;
    return box;
}


struct PlacedHudBox {
    float x;
    float y;
    float w;
    float h;
};

static bool HudBoxOverlapsAny(
    float x, float y, float w, float h,
    const PlacedHudBox* obs, int obsCnt, float gap
) {
    constexpr float kEps = 0.01f;
    for (int j = 0; j < obsCnt; ++j) {
        if (x < obs[j].x + obs[j].w + gap - kEps &&
            x + w > obs[j].x - gap + kEps &&
            y < obs[j].y + obs[j].h + gap - kEps &&
            y + h > obs[j].y - gap + kEps) {
            return true;
        }
    }
    return false;
}

static void ResolveHudBoxAgainstObstacles(
    float desX, float desY, float w, float h,
    int32_t alignX, int32_t alignY,
    float fVirtW, float fVirtH,
    const PlacedHudBox* obs, int obsCnt, float gap,
    float* outX, float* outY
) {
    float maxX = (std::max)(0.0f, fVirtW - w);
    float maxY = (std::max)(0.0f, fVirtH - h);
    desX = std::clamp(desX, 0.0f, maxX);
    desY = std::clamp(desY, 0.0f, maxY);

    if (obsCnt <= 0 || !HudBoxOverlapsAny(desX, desY, w, h, obs, obsCnt, gap)) {
        *outX = desX;
        *outY = desY;
        return;
    }

    constexpr float kEps = 0.01f;
    float candXs[16];
    float candYs[16];
    int nX = 0;
    int nY = 0;
    candXs[nX++] = desX;
    candYs[nY++] = desY;
    for (int j = 0; j < obsCnt; ++j) {
        candXs[nX++] = obs[j].x + obs[j].w + gap;
        candXs[nX++] = obs[j].x - gap - w;
        candYs[nY++] = obs[j].y + obs[j].h + gap;
        candYs[nY++] = obs[j].y - gap - h;
    }
    candXs[nX++] = 0.0f;
    candXs[nX++] = maxX;
    candYs[nY++] = 0.0f;
    candYs[nY++] = maxY;

    // 1. Prefer pure vertical displacement along x = desX
    bool  foundVert = false;
    bool  bestVertPref = false;
    float bestVertDist = 1e9f;
    float bestVertY = desY;
    for (int iy = 0; iy < nY; ++iy) {
        float cy = candYs[iy];
        if (cy < -kEps || cy > maxY + kEps) continue;
        cy = std::clamp(cy, 0.0f, maxY);
        if (HudBoxOverlapsAny(desX, cy, w, h, obs, obsCnt, gap)) continue;
        bool pref = true;
        if (alignY == 0)      pref = (cy >= desY - kEps);
        else if (alignY == 2) pref = (cy <= desY + kEps);
        else                  pref = (cy >= desY - kEps);
        float dist = std::fabs(cy - desY);
        bool better = false;
        if (!foundVert) {
            better = true;
        } else if (alignY != 1) {
            if (pref != bestVertPref) better = pref;
            else better = (dist < bestVertDist - kEps);
        } else {
            if (std::fabs(dist - bestVertDist) <= kEps) better = (pref && !bestVertPref);
            else better = (dist < bestVertDist);
        }
        if (better) {
            foundVert = true;
            bestVertPref = pref;
            bestVertDist = dist;
            bestVertY = cy;
        }
    }
    if (foundVert) {
        *outX = desX;
        *outY = bestVertY;
        return;
    }

    // 2. Horizontal fallback along y = desY when vertical column is full
    bool  foundHorz = false;
    bool  bestHorzPref = false;
    float bestHorzDist = 1e9f;
    float bestHorzX = desX;
    for (int ix = 0; ix < nX; ++ix) {
        float cx = candXs[ix];
        if (cx < -kEps || cx > maxX + kEps) continue;
        cx = std::clamp(cx, 0.0f, maxX);
        if (HudBoxOverlapsAny(cx, desY, w, h, obs, obsCnt, gap)) continue;
        bool pref = true;
        if (alignX == 0)      pref = (cx >= desX - kEps);
        else if (alignX == 2) pref = (cx <= desX + kEps);
        else                  pref = (cx >= desX - kEps);
        float dist = std::fabs(cx - desX);
        bool better = false;
        if (!foundHorz) {
            better = true;
        } else if (alignX != 1) {
            if (pref != bestHorzPref) better = pref;
            else better = (dist < bestHorzDist - kEps);
        } else {
            if (std::fabs(dist - bestHorzDist) <= kEps) better = (pref && !bestHorzPref);
            else better = (dist < bestHorzDist);
        }
        if (better) {
            foundHorz = true;
            bestHorzPref = pref;
            bestHorzDist = dist;
            bestHorzX = cx;
        }
    }
    if (foundHorz) {
        *outX = bestHorzX;
        *outY = desY;
        return;
    }

    // 3. Full 2D candidate search when both pure vertical and pure horizontal lines are blocked
    bool  found2D = false;
    float best2DDist = 1e9f;
    float best2DX = desX;
    float best2DY = desY;
    for (int ix = 0; ix < nX; ++ix) {
        float cx = candXs[ix];
        if (cx < -kEps || cx > maxX + kEps) continue;
        cx = std::clamp(cx, 0.0f, maxX);
        for (int iy = 0; iy < nY; ++iy) {
            float cy = candYs[iy];
            if (cy < -kEps || cy > maxY + kEps) continue;
            cy = std::clamp(cy, 0.0f, maxY);
            if (HudBoxOverlapsAny(cx, cy, w, h, obs, obsCnt, gap)) continue;
            float dist = std::fabs(cx - desX) + std::fabs(cy - desY);
            if (!found2D || dist < best2DDist - kEps) {
                found2D = true;
                best2DDist = dist;
                best2DX = cx;
                best2DY = cy;
            }
        }
    }
    if (found2D) {
        *outX = best2DX;
        *outY = best2DY;
        return;
    }

    *outX = desX;
    *outY = desY;
}

static void ResolveHudOverlayStackPass(
    const MinimapHudBox* mmOpt,
    int32_t virtW, int32_t virtH,
    const HudWidgetSpec* specs,
    HudOverlayLayout* out
) {
    constexpr float kGap = 4.0f;
    // Priority order: Minimap -> Speedometer -> Timer -> Prism Counter
    constexpr int kPriorityOrder[HUD_WIDGET_COUNT] = {
        HUD_WIDGET_SPEEDO,
        HUD_WIDGET_TIMER,
        HUD_WIDGET_PRISM
    };
    float fVirtW = static_cast<float>(virtW);
    float fVirtH = static_cast<float>(virtH);
    float pxPerUnit = fVirtH / 100.0f;

    PlacedHudBox obs[HUD_WIDGET_COUNT + 1]{};
    int obsCnt = 0;
    if (mmOpt != nullptr && mmOpt->active) {
        obs[obsCnt++] = {mmOpt->x, mmOpt->y, mmOpt->w, mmOpt->h};
    }

    // Precompute desired X for every active non-docked overlay so CL/CR columns can center cleanly
    float desXs[HUD_WIDGET_COUNT]{};
    for (int i = 0; i < HUD_WIDGET_COUNT; ++i) {
        if (!specs[i].active || specs[i].dockBesideMenu) continue;
        uint8_t anchor = (specs[i].pos < HUD_POS_COUNT) ? specs[i].pos : HUD_POS_TL;
        int32_t ax = 0, ay = 0;
        HudPosToAlignXY(anchor, &ax, &ay);
        float w = specs[i].w;
        float baseX = (ax == 1) ? ((fVirtW - w) * 0.5f) : ((ax == 2) ? (fVirtW - w) : 0.0f);
        desXs[i] = std::clamp(baseX + static_cast<float>(specs[i].offX) * pxPerUnit, 0.0f, (std::max)(0.0f, fVirtW - w));
    }

    for (int pIdx = 0; pIdx < HUD_WIDGET_COUNT; ++pIdx) {
        int i = kPriorityOrder[pIdx];
        if (!specs[i].active || specs[i].dockBesideMenu) continue;

        uint8_t anchor = (specs[i].pos < HUD_POS_COUNT) ? specs[i].pos : HUD_POS_TL;
        int32_t alignX = 0;
        int32_t alignY = 0;
        HudPosToAlignXY(anchor, &alignX, &alignY);

        float w = specs[i].w;
        float h = specs[i].h;
        float desX = desXs[i];
        float baseY = 0.0f;
        if (alignY == 0) {
            baseY = 0.0f;
        } else if (alignY == 2) {
            baseY = fVirtH - h;
        } else {
            bool mmSharesCenterCol = (mmOpt != nullptr && mmOpt->active && mmOpt->alignY == 1 &&
                                      desX < mmOpt->x + mmOpt->w + kGap && desX + w > mmOpt->x - kGap);
            if (mmSharesCenterCol) {
                baseY = mmOpt->y + mmOpt->h + kGap;
            } else {
                float colH = 0.0f;
                int colCnt = 0;
                for (int k = 0; k < HUD_WIDGET_COUNT; ++k) {
                    int j = kPriorityOrder[k];
                    if (!specs[j].active || specs[j].dockBesideMenu) continue;
                    uint8_t jAnchor = (specs[j].pos < HUD_POS_COUNT) ? specs[j].pos : HUD_POS_TL;
                    if (jAnchor != anchor) continue;
                    if (desXs[j] < desX + w + kGap && desXs[j] + specs[j].w > desX - kGap) {
                        if (colCnt > 0) colH += kGap;
                        colH += specs[j].h;
                        ++colCnt;
                    }
                }
                baseY = (colCnt > 0)
                    ? std::clamp((fVirtH - colH) * 0.5f, 0.0f, (std::max)(0.0f, fVirtH - colH))
                    : ((fVirtH - h) * 0.5f);
            }
        }

        float desY = std::clamp(baseY + static_cast<float>(specs[i].offY) * pxPerUnit, 0.0f, (std::max)(0.0f, fVirtH - h));
        float finalX = desX;
        float finalY = desY;
        ResolveHudBoxAgainstObstacles(
            desX, desY, w, h, alignX, alignY, fVirtW, fVirtH, obs, obsCnt, kGap, &finalX, &finalY
        );

        out->rect[i].x = finalX;
        out->rect[i].y = finalY;
        out->rect[i].valid = true;
        obs[obsCnt++] = {finalX, finalY, w, h};
    }
}

static void LayoutHudWidgetSpecs(
    uint8_t* sm, uint8_t* ws, uint32_t expectedState,
    int32_t virtW, int32_t virtH,
    const HudWidgetSpec* specs, HudOverlayLayout* out
) {
    *out = HudOverlayLayout{};
    float fVirtW = static_cast<float>(virtW);
    float fVirtH = static_cast<float>(virtH);
    float pxPerUnit = fVirtH / 100.0f;

    for (int i = 0; i < HUD_WIDGET_COUNT; ++i) {
        if (!specs[i].active) continue;
        if (specs[i].dockBesideMenu) {
            ComputeMenuPreviewBesidePos(
                expectedState, specs[i].w, specs[i].h, virtW, virtH,
                &out->rect[i].x, &out->rect[i].y
            );
            out->rect[i].valid = true;
        }
    }

    if (g_hudAutoStack == 0) {
        for (int i = 0; i < HUD_WIDGET_COUNT; ++i) {
            if (!specs[i].active || specs[i].dockBesideMenu) continue;
            uint8_t anchor = (specs[i].pos < HUD_POS_COUNT) ? specs[i].pos : HUD_POS_TL;
            int32_t alignX = 0;
            int32_t alignY = 0;
            HudPosToAlignXY(anchor, &alignX, &alignY);
            float w = specs[i].w;
            float h = specs[i].h;
            float baseX = (alignX == 1) ? ((fVirtW - w) * 0.5f) : ((alignX == 2) ? (fVirtW - w) : 0.0f);
            float baseY = (alignY == 1) ? ((fVirtH - h) * 0.5f) : ((alignY == 2) ? (fVirtH - h) : 0.0f);
            float maxX = (std::max)(0.0f, fVirtW - w);
            float maxY = (std::max)(0.0f, fVirtH - h);
            out->rect[i].x = std::clamp(baseX + static_cast<float>(specs[i].offX) * pxPerUnit, 0.0f, maxX);
            out->rect[i].y = std::clamp(baseY + static_cast<float>(specs[i].offY) * pxPerUnit, 0.0f, maxY);
            out->rect[i].valid = true;
        }
        return;
    }

    MinimapHudBox mm = ComputeMinimapHudBox(sm, ws, virtW, virtH, expectedState, specs);
    if (!mm.active || mm.vis <= 0.0f) {
        ResolveHudOverlayStackPass(nullptr, virtW, virtH, specs, out);
    } else if (mm.vis >= 0.999f) {
        ResolveHudOverlayStackPass(&mm, virtW, virtH, specs, out);
    } else {
        HudOverlayLayout withoutMm = *out;
        HudOverlayLayout withMm = *out;
        ResolveHudOverlayStackPass(nullptr, virtW, virtH, specs, &withoutMm);
        ResolveHudOverlayStackPass(&mm, virtW, virtH, specs, &withMm);
        float ease = 1.0f - (1.0f - mm.vis) * (1.0f - mm.vis);
        for (int i = 0; i < HUD_WIDGET_COUNT; ++i) {
            if (!specs[i].active || specs[i].dockBesideMenu) continue;
            if (withoutMm.rect[i].valid && withMm.rect[i].valid) {
                float maxX = (std::max)(0.0f, fVirtW - specs[i].w);
                float maxY = (std::max)(0.0f, fVirtH - specs[i].h);
                out->rect[i].x = std::clamp(withoutMm.rect[i].x + (withMm.rect[i].x - withoutMm.rect[i].x) * ease, 0.0f, maxX);
                out->rect[i].y = std::clamp(withoutMm.rect[i].y + (withMm.rect[i].y - withoutMm.rect[i].y) * ease, 0.0f, maxY);
                out->rect[i].valid = true;
            }
        }
    }
}

static void MeasureAllHudWidgets(uint8_t* ws, uint32_t expectedState, HudWidgetSpec* outSpecs) {
    MeasureHudTimerOverlay(ws, expectedState, &outSpecs[HUD_WIDGET_TIMER]);
    MeasureHudPrismCounterOverlay(ws, expectedState, &outSpecs[HUD_WIDGET_PRISM]);
    MeasureHudSpeedometerOverlay(ws, expectedState, &outSpecs[HUD_WIDGET_SPEEDO]);
}

static void ComputeHudOverlayLayoutForState(uint8_t* ws, uint32_t expectedState, HudOverlayLayout* out) {
    *out = HudOverlayLayout{};
    uint8_t* sm = GetScreenMgr();
    if (sm == nullptr || *reinterpret_cast<const uint32_t*>(sm + 0x50) != expectedState) return;
    int32_t virtW = *reinterpret_cast<const int32_t*>(sm + 0x24);
    int32_t virtH = *reinterpret_cast<const int32_t*>(sm + 0x28);
    if (virtW <= 0 || virtH <= 0) return;

    HudWidgetSpec specs[HUD_WIDGET_COUNT]{};
    MeasureAllHudWidgets(ws, expectedState, specs);
    LayoutHudWidgetSpecs(sm, ws, expectedState, virtW, virtH, specs, out);
}

static void __cdecl RenderHudOverlaysWorld_Impl(uint8_t* renderer, uint8_t* ws) {
    RenderGhostEdgeTimer2D(ws);
    RenderOffscreenGhostIndicators(renderer, ws);
    UpdateSpeedometerTracker(renderer, ws);
    HudOverlayLayout layout{};
    ComputeHudOverlayLayoutForState(ws, 0x11u, &layout);
    RenderHudTimerOverlay(renderer, ws, 0x11u, &layout);
    RenderHudPrismCounterOverlay(renderer, ws, 0x11u, &layout);
    RenderHudSpeedometerOverlay(renderer, ws, 0x11u, &layout);
}

static void __declspec(naked) hk_worldEnd2DHudTimer() {
    __asm {
        pushfd
        pushad
        push edi
        push ecx
        call RenderHudOverlaysWorld_Impl
        add esp, 8
        popad
        popfd
        mov eax, 0x406690
        jmp eax
    }
}

static void __cdecl RenderHudTimerPause_Impl(uint8_t* renderer) {
    uint8_t* ws = GetWorldScreen();
    UpdateOptionsTooltipForState(0x12u);
    RenderMinimapMenuPreview(renderer, ws, 0x12u);
    HudOverlayLayout layout12{};
    ComputeHudOverlayLayoutForState(ws, 0x12u, &layout12);
    RenderHudTimerOverlay(renderer, ws, 0x12u, &layout12);
    RenderHudPrismCounterOverlay(renderer, ws, 0x12u, &layout12);
    RenderHudSpeedometerOverlay(renderer, ws, 0x12u, &layout12);
    RenderOptionsTooltipOverlay(renderer, 0x12u);

    UpdateOptionsTooltipForState(9u);
    RenderMinimapMenuPreview(renderer, ws, 9u);
    HudOverlayLayout layout9{};
    ComputeHudOverlayLayoutForState(ws, 9u, &layout9);
    RenderHudTimerOverlay(renderer, ws, 9u, &layout9);
    RenderHudPrismCounterOverlay(renderer, ws, 9u, &layout9);
    RenderHudSpeedometerOverlay(renderer, ws, 9u, &layout9);
    RenderOptionsTooltipOverlay(renderer, 9u);
}

static void __declspec(naked) hk_menuEnd2DHudTimer() {
    __asm {
        pushfd
        pushad
        push ecx
        call RenderHudTimerPause_Impl
        add esp, 4
        popad
        popfd
        mov eax, 0x406690
        jmp eax
    }
}

} // namespace

namespace edgemod {

int32_t __cdecl ComputeMinimapAlignedY(
    uint8_t* ws, uint32_t expectedState,
    int32_t alignX, int32_t alignY, int32_t offX, int32_t offY,
    int32_t boxW, int32_t boxH, int32_t virtW, int32_t virtH
) {
    if (g_hudAutoStack == 0 || alignY != 1 || (alignX != 0 && alignX != 2)) {
        return ComputeMinimapAlignedYFromSpecs(alignX, alignY, offX, offY, boxW, boxH, virtW, virtH, nullptr);
    }
    HudWidgetSpec specs[HUD_WIDGET_COUNT]{};
    MeasureAllHudWidgets(ws, expectedState, specs);
    return ComputeMinimapAlignedYFromSpecs(alignX, alignY, offX, offY, boxW, boxH, virtW, virtH, specs);
}

void __cdecl GetHudWidgetDisplaySize(uint8_t widgetKind, bool inPause, float* outW, float* outH) {
    float w = 0.0f;
    float h = 0.0f;
    if (widgetKind == 0) {
        uint8_t mode = (g_timerMode == 0) ? 3u : g_timerMode;
        constexpr int kPanelW = 200;
        constexpr int kPadY   = 8;
        constexpr int kRowH   = 18;
        constexpr int kRowGap = 6;
        constexpr int kBarH   = 6;
        int curY = kPadY;
        if (mode == 1 || mode == 3) curY += kRowH + kRowGap;
        if (mode == 2 || mode == 3) curY += kRowH + kRowGap;
        int panelH = curY + kBarH + kPadY;
        float s = std::clamp(g_timerSize, 0.25f, 2.0f);
        w = static_cast<float>(kPanelW) * s;
        h = static_cast<float>(panelH) * s;
    } else if (widgetKind == 1) {
        uint8_t type = (g_prismCounterType == 0) ? 2u : g_prismCounterType;
        int32_t collected = 7;
        int32_t total = 10;
        if (inPause) {
            uint8_t* ws = GetWorldScreen();
            uint8_t* level = GetLevel();
            if (ws != nullptr && ws[0x2120] != 0 && level != nullptr) {
                int32_t lvTotal = *reinterpret_cast<const int16_t*>(level + 0x7c);
                int32_t lvCol   = *reinterpret_cast<const int32_t*>(ws + 0x11c);
                if (lvTotal > 0) {
                    total = lvTotal;
                    collected = (lvCol > 0) ? lvCol : 0;
                }
            }
        }
        bool showGrid = (type == 2 && total <= 20);
        constexpr int kPadX = 10;
        constexpr int kPadY = 8;
        constexpr int kDot = 10;
        constexpr int kDotGap = 4;
        constexpr int kRowH = 18;
        constexpr int kIconGap = 8;
        int panelW = 0;
        int panelH = 0;
        if (showGrid) {
            int cols = (total <= 10) ? total : 10;
            int rows = (total <= 10) ? 1 : 2;
            panelW = 2 * kPadX + cols * kDot + (cols - 1) * kDotGap;
            panelH = 2 * kPadY + rows * kDot + (rows - 1) * kDotGap;
        } else {
            wchar_t cntBuf[32];
            EdgeWString cntWs;
            FormatPrismRatioWstr(collected, total, cntBuf, 32, &cntWs);
            int textW = MeasureTextWidth(&cntWs, 0x2000, 1);
            if (textW <= 0) textW = static_cast<int>(cntWs.size) * 12;
            panelW = 2 * kPadX + kDot + kIconGap + textW;
            panelH = 2 * kPadY + kRowH;
        }
        float s = std::clamp(g_prismCounterSize, 0.25f, 2.0f);
        w = static_cast<float>(panelW) * s;
        h = static_cast<float>(panelH) * s;
    } else if (widgetKind == 2) {
        EffectiveMinimapMetrics eff{};
        GetEffectiveMinimapMetrics(&eff);
        w = eff.width;
        h = eff.height;
        if (inPause) {
            uint8_t* sm = GetScreenMgr();
            uint8_t* ws = GetWorldScreen();
            if (sm != nullptr && ws != nullptr && ws[0x2120] != 0) {
                double camAngle = reinterpret_cast<double(__thiscall*)(void*)>(0x478950)(sm + 0xa0);
                double diffDeg = *reinterpret_cast<const double*>(0x586ae0) - camAngle;
                int rot = static_cast<int>(diffDeg) / 90;
                rot &= 0x80000003;
                if (rot < 0) rot = ((rot - 1) | ~3) + 1;
                if (rot == 1 || rot == 3) {
                    std::swap(w, h);
                }
            }
        }
    } else if (widgetKind == 3) {
        constexpr int kPanelW = 200;
        constexpr int kPanelH = 8 + 18 + 6 + 6 + 8;
        float s = std::clamp(g_speedometerSize, 0.25f, 2.0f);
        w = static_cast<float>(kPanelW) * s;
        h = static_cast<float>(kPanelH) * s;
    }
    if (outW != nullptr) *outW = w;
    if (outH != nullptr) *outH = h;
}

} // namespace edgemod

void RegisterHudOverlays() {
    const uint8_t exEnd2d[5] = {0xe8, 0x11, 0xb0, 0xf8, 0xff};
    RegRelCall(0x47b67a, exEnd2d, 5, 5, &hk_worldEnd2DHudTimer);

    const uint8_t exMenuEnd2d[5] = {0xe8, 0xd3, 0x9d, 0xf6, 0xff};
    RegRelCall(0x49c8b8, exMenuEnd2d, 5, 5, &hk_menuEnd2DHudTimer);
}
