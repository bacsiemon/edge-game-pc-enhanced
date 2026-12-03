#include "mod_state.h"
#include "mod_smooth_shared.h"
#include <d3d9.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <unordered_map>
#include <vector>

namespace edgemod {

uint8_t g_colorTheme = 0; // 0=pc, 1=mobile, 2=java, 3=custom
CustomThemeSettings g_customTheme{};
uint8_t g_customThemeInited = 0;

CustomThemeSettings MakePresetThemeSettings(uint8_t preset) {
    CustomThemeSettings s{};
    if (preset == 1u) {
        s.terrain          = 1;
        s.wallGradient     = 1;
        s.planets          = 1;
        s.stars            = 1;
        s.playerCube       = 1;
        s.darkCube         = 1;
        s.cubeDistortion   = 0;
        s.prisms           = 1;
        s.movingPlatforms  = 1;
        s.platformBorders  = 1;
        s.fallingPlatforms = 1;
        s.bumpers          = 1;
        s.switches         = 1;
        s.hintTile         = 1;
        s.hintGhost        = 1;
        s.cubeShatter      = 1;
        s.shrinkers        = 1;
        s.finishPlatform   = 1;
        s.finishEffect     = 1;
    } else if (preset == 2u) {
        s.terrain          = 2;
        s.wallGradient     = 0;
        s.planets          = 2;
        s.stars            = 1;
        s.playerCube       = 2;
        s.darkCube         = 2;
        s.cubeDistortion   = 1;
        s.prisms           = 2;
        s.movingPlatforms  = 2;
        s.platformBorders  = 2;
        s.fallingPlatforms = 2;
        s.bumpers          = 2;
        s.switches         = 2;
        s.hintTile         = 2;
        s.hintGhost        = 2;
        s.cubeShatter      = 2;
        s.shrinkers        = 2;
        s.finishPlatform   = 2;
        s.finishEffect     = 2;
    }
    return s;
}

CustomThemeSettings ClampCustomThemeSettings(CustomThemeSettings s) {
    auto clamp3 = [](uint8_t v) -> uint8_t { return (v <= 2u) ? v : 0u; };
    auto clamp2 = [](uint8_t v) -> uint8_t { return (v != 0u) ? 1u : 0u; };
    s.terrain          = clamp3(s.terrain);
    s.wallGradient     = clamp2(s.wallGradient);
    s.planets          = clamp3(s.planets);
    s.stars            = clamp2(s.stars);
    s.playerCube       = clamp3(s.playerCube);
    s.darkCube         = clamp3(s.darkCube);
    s.cubeDistortion   = clamp2(s.cubeDistortion);
    s.prisms           = clamp3(s.prisms);
    s.movingPlatforms  = clamp3(s.movingPlatforms);
    s.platformBorders  = clamp3(s.platformBorders);
    s.fallingPlatforms = clamp3(s.fallingPlatforms);
    s.bumpers          = clamp3(s.bumpers);
    s.switches         = clamp3(s.switches);
    s.hintTile         = clamp3(s.hintTile);
    s.hintGhost        = clamp3(s.hintGhost);
    s.cubeShatter      = clamp3(s.cubeShatter);
    s.shrinkers        = clamp3(s.shrinkers);
    s.finishPlatform   = clamp3(s.finishPlatform);
    s.finishEffect     = clamp3(s.finishEffect);
    return s;
}

CustomThemeSettings GetEffectiveTheme() {
    CustomThemeSettings s{};
    if (g_colorTheme <= 2u) {
        s = MakePresetThemeSettings(g_colorTheme);
    } else {
        s = ClampCustomThemeSettings(g_customTheme);
    }
    ApplyGraphicsPreviewThemeOverrides(&s);
    return s;
}

void SyncEffectiveThemeGlobals() {
    CustomThemeSettings eff = GetEffectiveTheme();
    g_finishEffect   = eff.finishEffect;
    g_finishPlatform = eff.finishPlatform;
    g_cubeDistortion = eff.cubeDistortion;
    OnColorThemeChanged();
}

void OnColorThemeChanged() {
    uint8_t count = *reinterpret_cast<uint8_t*>(0x5f87c9);
    void** bound = *reinterpret_cast<void***>(0x5f87cc);
    if (bound != nullptr && count > 0) {
        std::memset(bound, 0, static_cast<size_t>(count) * sizeof(void*));
    }
}

} // namespace edgemod

namespace {

using namespace edgemod;

struct Rgb8 {
    uint8_t r, g, b;
};

// Exact Android gLevelPalette (4 themes x 11 RGBs) from libcgame.so @ 0x7a51c8:
// [0]=top odd, [1]=top even, [2]=left top, [3]=left bottom, [4]=right top, [5]=right bottom,
// [6]=planet top, [7]=planet left top, [8]=planet left bottom, [9]=planet right top, [10]=planet right bottom
static const Rgb8 kAndroidLevelPalette[4][11] = {
    {
        {0xfe, 0xfe, 0xff}, {0xfa, 0xfa, 0xfa}, {0xeb, 0xed, 0xee}, {0x85, 0x8f, 0x9b},
        {0xd2, 0xd5, 0xd7}, {0x6b, 0x77, 0x83}, {0x99, 0x9f, 0xa7}, {0x70, 0x78, 0x89},
        {0x25, 0x2a, 0x34}, {0x6a, 0x70, 0x82}, {0x1c, 0x21, 0x2a}
    },
    {
        {0xd0, 0xd4, 0xd8}, {0xd4, 0xd8, 0xdc}, {0x9c, 0x9d, 0xac}, {0x31, 0x33, 0x3a},
        {0x95, 0x96, 0xa4}, {0x1f, 0x25, 0x2c}, {0x6f, 0x74, 0x78}, {0x56, 0x5b, 0x65},
        {0x24, 0x28, 0x2d}, {0x51, 0x55, 0x60}, {0x1e, 0x22, 0x25}
    },
    {
        {0x78, 0x7e, 0x91}, {0x7b, 0x81, 0x94}, {0x59, 0x5f, 0x71}, {0x13, 0x17, 0x16},
        {0x55, 0x5c, 0x6c}, {0x08, 0x0c, 0x08}, {0x36, 0x3a, 0x3b}, {0x2c, 0x31, 0x34},
        {0x19, 0x1c, 0x1d}, {0x2a, 0x2e, 0x31}, {0x17, 0x1a, 0x1b}
    },
    {
        {0x51, 0x5a, 0x6a}, {0x54, 0x5b, 0x69}, {0x3e, 0x48, 0x55}, {0x0f, 0x14, 0x19},
        {0x3c, 0x45, 0x52}, {0x08, 0x0d, 0x11}, {0x20, 0x26, 0x29}, {0x1a, 0x20, 0x24},
        {0x0f, 0x13, 0x16}, {0x19, 0x1f, 0x23}, {0x0e, 0x12, 0x14}
    }
};

// Java static level tileset & planet palettes (from tileset_res_01..04.png, shadowall_01..04.spr, shadow.spr)
static const Rgb8 kJavaLevelPalette[4][11] = {
    {
        {0xfc, 0xfc, 0xfc}, {0xf8, 0xf8, 0xfc}, {0xde, 0xde, 0xee}, {0x62, 0x75, 0x83},
        {0xca, 0xcd, 0xe0}, {0x58, 0x6c, 0x7a}, {0x94, 0x9c, 0xac}, {0x70, 0x78, 0x8c},
        {0x20, 0x28, 0x34}, {0x62, 0x6a, 0x7e}, {0x16, 0x1c, 0x26}
    },
    {
        {0xf5, 0xf3, 0xf9}, {0xea, 0xec, 0xf1}, {0x9c, 0x9d, 0xac}, {0x18, 0x20, 0x29},
        {0x8b, 0x8d, 0x9c}, {0x14, 0x1a, 0x20}, {0x74, 0x7c, 0x84}, {0x54, 0x5d, 0x6a},
        {0x1a, 0x20, 0x28}, {0x48, 0x50, 0x5d}, {0x12, 0x16, 0x1e}
    },
    {
        {0x7b, 0x81, 0x94}, {0x7b, 0x81, 0x94}, {0x5a, 0x61, 0x73}, {0x04, 0x0c, 0x08},
        {0x4a, 0x55, 0x62}, {0x00, 0x08, 0x04}, {0x46, 0x4d, 0x5c}, {0x32, 0x39, 0x46},
        {0x10, 0x14, 0x19}, {0x2a, 0x30, 0x3c}, {0x0a, 0x0e, 0x12}
    },
    {
        {0x51, 0x5a, 0x6a}, {0x54, 0x5b, 0x69}, {0x39, 0x48, 0x52}, {0x04, 0x0c, 0x10},
        {0x31, 0x40, 0x4a}, {0x00, 0x08, 0x0c}, {0x2c, 0x33, 0x3d}, {0x1e, 0x26, 0x30},
        {0x08, 0x0c, 0x10}, {0x18, 0x1f, 0x28}, {0x04, 0x07, 0x0a}
    }
};

// Exact Java moving platform palettes (from plateform.spr / plateform_big.spr pal[0..3]:
// [0]=top, [1]=left top, [2]=left bottom, [3]=right top, [4]=right bottom)
static const Rgb8 kJavaMovingPlatPalette[4][5] = {
    {{0xfc, 0xfc, 0xfc}, {0xc5, 0xc7, 0xd6}, {0xb4, 0xb6, 0xcd}, {0xbd, 0xc2, 0xcd}, {0xac, 0xb2, 0xbd}},
    {{0xec, 0xec, 0xec}, {0x7b, 0x7d, 0x94}, {0x6a, 0x6d, 0x83}, {0x70, 0x74, 0x80}, {0x5a, 0x65, 0x73}},
    {{0x7b, 0x81, 0x94}, {0x41, 0x4c, 0x52}, {0x39, 0x3c, 0x4a}, {0x39, 0x44, 0x4a}, {0x31, 0x3b, 0x41}},
    {{0x52, 0x59, 0x6a}, {0x41, 0x47, 0x53}, {0x31, 0x38, 0x41}, {0x39, 0x3c, 0x41}, {0x29, 0x32, 0x39}}
};

// Exact Android moving platform rainbow border palette (libcgame.so gPlatformPalette @ 0x7a5014):
// [theme 0..3][step 0..8][0=top, 1=left (+Z), 2=right (+X)]
static const Rgb8 kAndroidPlatEdgePalette[4][9][3] = {
    {
        {{0xf7, 0xe0, 0xff}, {0xe9, 0xae, 0xff}, {0xdc, 0x7a, 0xff}},
        {{0xff, 0xde, 0xf8}, {0xff, 0xab, 0xed}, {0xff, 0x78, 0xe2}},
        {{0xff, 0xe9, 0xe3}, {0xff, 0xc1, 0xaf}, {0xff, 0xc8, 0x3d}},
        {{0xff, 0xe5, 0xa3}, {0xff, 0xd7, 0x71}, {0xff, 0xc8, 0x3d}},
        {{0xea, 0xff, 0x9e}, {0xca, 0xff, 0x06}, {0xbc, 0xf0, 0x00}},
        {{0xcb, 0xff, 0xb2}, {0x86, 0xff, 0x4c}, {0x5b, 0xed, 0x18}},
        {{0xbf, 0xf1, 0xff}, {0x72, 0xdf, 0xfe}, {0x3c, 0xc9, 0xf0}},
        {{0xd1, 0xdf, 0xff}, {0xab, 0xc4, 0xff}, {0x78, 0xa0, 0xff}},
        {{0xe8, 0xe0, 0xff}, {0xcd, 0xbe, 0xff}, {0xa7, 0x8c, 0xff}}
    },
    {
        {{0xf2, 0xd0, 0xff}, {0xe4, 0x9c, 0xff}, {0xd6, 0x66, 0xff}},
        {{0xff, 0xce, 0xf4}, {0xff, 0x99, 0xe9}, {0xff, 0x64, 0xdc}},
        {{0xfe, 0xdd, 0xd3}, {0xff, 0xb3, 0x9d}, {0xff, 0xc1, 0x27}},
        {{0xff, 0xe0, 0x91}, {0xff, 0xd1, 0x5d}, {0xff, 0xc1, 0x27}},
        {{0xe5, 0xff, 0x8c}, {0xbf, 0xf8, 0x00}, {0xb2, 0xe8, 0x00}},
        {{0xbe, 0xff, 0xa0}, {0x77, 0xff, 0x36}, {0x4a, 0xec, 0x00}},
        {{0xae, 0xed, 0xff}, {0x5d, 0xda, 0xff}, {0x16, 0xcb, 0xff}},
        {{0xc1, 0xd3, 0xff}, {0x99, 0xb7, 0xff}, {0x64, 0x92, 0xff}},
        {{0xdd, 0xd0, 0xff}, {0xc0, 0xad, 0xff}, {0x98, 0x79, 0xff}}
    },
    {
        {{0xf8, 0xd4, 0xff}, {0xe2, 0x88, 0xff}, {0xcd, 0x38, 0xff}},
        {{0xff, 0xd1, 0xf9}, {0xff, 0x83, 0xe8}, {0xff, 0x35, 0xd7}},
        {{0xff, 0xe2, 0xd9}, {0xff, 0xa5, 0x89}, {0xff, 0xae, 0x00}},
        {{0xff, 0xdb, 0x77}, {0xff, 0xc6, 0x2a}, {0xff, 0xae, 0x00}},
        {{0xe3, 0xff, 0x6f}, {0xb2, 0xff, 0x00}, {0x9c, 0xed, 0x00}},
        {{0xb4, 0xff, 0x8e}, {0x4a, 0xff, 0x00}, {0x08, 0xe8, 0x00}},
        {{0xa2, 0xee, 0xff}, {0x2b, 0xd2, 0xff}, {0x00, 0xb0, 0xed}},
        {{0xbd, 0xd3, 0xff}, {0x83, 0xa9, 0xff}, {0x35, 0x72, 0xff}},
        {{0xe1, 0xd4, 0xff}, {0xb7, 0xa0, 0xff}, {0x7d, 0x53, 0xff}}
    },
    {
        {{0xe7, 0xab, 0xff}, {0xce, 0x50, 0xff}, {0xb3, 0x00, 0xf7}},
        {{0xff, 0xa7, 0xec}, {0xff, 0x4b, 0xd6}, {0xf7, 0x00, 0xbe}},
        {{0xff, 0xc0, 0xaf}, {0xff, 0x79, 0x52}, {0xf1, 0x8b, 0x00}},
        {{0xff, 0xc7, 0x3c}, {0xf7, 0xab, 0x00}, {0xf1, 0x8b, 0x00}},
        {{0xd1, 0xff, 0x34}, {0x8e, 0xf1, 0x00}, {0x77, 0xd6, 0x00}},
        {{0x8e, 0xff, 0x57}, {0x15, 0xf1, 0x00}, {0x00, 0xd0, 0x00}},
        {{0x6f, 0xdf, 0xff}, {0x00, 0xb9, 0xf7}, {0x00, 0x8d, 0xd6}},
        {{0x90, 0xb1, 0xff}, {0x4b, 0x80, 0xff}, {0x00, 0x43, 0xf7}},
        {{0xc1, 0xab, 0xff}, {0x8f, 0x6d, 0xff}, {0x49, 0x13, 0xff}}
    }
};

// Exact Java moving platform rainbow border palette (plateform.spr / plateform_big.spr frame[1..9]):
// [0] for themes 0..2 (pal[0..2] share identical rainbow colors), [1] for theme 3 (pal[3])
static const Rgb8 kJavaPlatEdgePalette[2][9][3] = {
    {
        {{0xbf, 0xf1, 0xff}, {0x72, 0xdf, 0xfe}, {0x3c, 0xc9, 0xf0}},
        {{0xd1, 0xdf, 0xff}, {0xab, 0xc4, 0xff}, {0x78, 0xa0, 0xff}},
        {{0xe8, 0xe0, 0xff}, {0xcd, 0xbe, 0xff}, {0xa7, 0x8c, 0xff}},
        {{0xf7, 0xe0, 0xff}, {0xe9, 0xae, 0xff}, {0xdc, 0x7a, 0xff}},
        {{0xff, 0xde, 0xf8}, {0xff, 0xab, 0xed}, {0xff, 0x78, 0xe2}},
        {{0xff, 0xe9, 0xe3}, {0xff, 0xc1, 0xaf}, {0xff, 0xc8, 0x3d}},
        {{0xff, 0xe5, 0xa3}, {0xff, 0xd7, 0x71}, {0xff, 0xc8, 0x3d}},
        {{0xea, 0xff, 0x9e}, {0xd4, 0xfc, 0x48}, {0xbc, 0xf0, 0x00}},
        {{0xcb, 0xff, 0xb2}, {0x86, 0xff, 0x4c}, {0x5b, 0xed, 0x18}}
    },
    {
        {{0xa6, 0xf1, 0xff}, {0x33, 0xd6, 0xff}, {0x00, 0xb5, 0xef}},
        {{0xc1, 0xd6, 0xff}, {0x88, 0xae, 0xff}, {0x3c, 0x78, 0xff}},
        {{0xe3, 0xd7, 0xff}, {0xbb, 0xa5, 0xff}, {0x82, 0x5a, 0xff}},
        {{0xfa, 0xd7, 0xff}, {0xe5, 0x8d, 0xff}, {0xd1, 0x3f, 0xff}},
        {{0xff, 0xd4, 0xfb}, {0xff, 0x88, 0xeb}, {0xff, 0x3c, 0xda}},
        {{0xff, 0xe5, 0xdc}, {0xff, 0xa9, 0x8e}, {0xff, 0xb4, 0x00}},
        {{0xff, 0xdf, 0x7c}, {0xff, 0xca, 0x32}, {0xff, 0xb4, 0x00}},
        {{0xe6, 0xff, 0x75}, {0xc6, 0xff, 0x00}, {0xa2, 0xef, 0x00}},
        {{0xb8, 0xff, 0x93}, {0x51, 0xff, 0x00}, {0x11, 0xeb, 0x00}}
    }
};

// Exact Java bumper palettes (from bumpers.spr pal[0..3]:
// [0]=roof (frame 2), [1..2]=left flat solid (frame 1), [3..4]=right flat solid (frame 0))
static const Rgb8 kJavaBumperPalette[4][5] = {
    {{0xe8, 0xe8, 0xf0}, {0xbc, 0xc0, 0xd4}, {0xbc, 0xc0, 0xd4}, {0xac, 0xb4, 0xc4}, {0xac, 0xb4, 0xc4}},
    {{0xe8, 0xe8, 0xf0}, {0x90, 0x94, 0xa4}, {0x90, 0x94, 0xa4}, {0x7c, 0x80, 0x94}, {0x7c, 0x80, 0x94}},
    {{0x78, 0x80, 0x94}, {0x3c, 0x48, 0x4c}, {0x3c, 0x48, 0x4c}, {0x34, 0x3c, 0x40}, {0x34, 0x3c, 0x40}},
    {{0x50, 0x58, 0x68}, {0x34, 0x3c, 0x40}, {0x34, 0x3c, 0x40}, {0x2c, 0x38, 0x40}, {0x2c, 0x38, 0x40}}
};

// Exact 4x18 palette table from Java bumpers.spr pal[0..3] (roof frames 2..4 & side frames 0..1, 5..18)
static const Rgb8 kJavaBumperSprPal[4][18] = {
    {{0x00, 0x00, 0x00}, {0xe8, 0xe8, 0xf0}, {0xdc, 0xdc, 0xe4}, {0xd4, 0xd4, 0xdc}, {0xc8, 0xc8, 0xd4}, {0xbc, 0xc0, 0xcc}, {0xb0, 0xb4, 0xc0}, {0xa8, 0xa8, 0xb8}, {0x9c, 0xa0, 0xb0}, {0x90, 0x94, 0xa4}, {0x84, 0x88, 0x9c}, {0x7c, 0x80, 0x94}, {0x68, 0x6c, 0x78}, {0x54, 0x58, 0x60}, {0x40, 0x44, 0x48}, {0x30, 0x30, 0x30}, {0xbc, 0xc0, 0xd4}, {0xac, 0xb4, 0xc4}},
    {{0x00, 0x00, 0x00}, {0xe8, 0xe8, 0xf0}, {0xdc, 0xdc, 0xe4}, {0xd4, 0xd4, 0xdc}, {0xc8, 0xc8, 0xd4}, {0xbc, 0xc0, 0xcc}, {0xb0, 0xb4, 0xc0}, {0xa8, 0xa8, 0xb8}, {0x9c, 0xa0, 0xb0}, {0x90, 0x94, 0xa4}, {0x84, 0x88, 0x9c}, {0x7c, 0x80, 0x94}, {0x68, 0x6c, 0x78}, {0x54, 0x58, 0x60}, {0x40, 0x44, 0x48}, {0x30, 0x30, 0x30}, {0x90, 0x94, 0xa4}, {0x7c, 0x80, 0x94}},
    {{0x00, 0x00, 0x00}, {0x78, 0x80, 0x94}, {0xa8, 0xa8, 0xb0}, {0x9c, 0x9c, 0xa4}, {0x94, 0x94, 0x9c}, {0x8c, 0x8c, 0x90}, {0x80, 0x80, 0x84}, {0x74, 0x74, 0x78}, {0x68, 0x68, 0x6c}, {0x60, 0x60, 0x60}, {0x54, 0x54, 0x54}, {0x48, 0x48, 0x48}, {0x3c, 0x3c, 0x3c}, {0x30, 0x30, 0x34}, {0x28, 0x28, 0x28}, {0x1c, 0x1c, 0x1c}, {0x3c, 0x48, 0x4c}, {0x34, 0x3c, 0x40}},
    {{0x00, 0x00, 0x00}, {0x50, 0x58, 0x68}, {0x88, 0x90, 0x94}, {0x7c, 0x84, 0x88}, {0x70, 0x78, 0x7c}, {0x68, 0x6c, 0x74}, {0x5c, 0x60, 0x68}, {0x50, 0x58, 0x5c}, {0x48, 0x4c, 0x54}, {0x40, 0x44, 0x48}, {0x38, 0x3c, 0x40}, {0x30, 0x34, 0x34}, {0x28, 0x2c, 0x2c}, {0x20, 0x24, 0x20}, {0x18, 0x1c, 0x18}, {0x10, 0x14, 0x10}, {0x34, 0x3c, 0x40}, {0x2c, 0x38, 0x40}}
};

// Exact Java falling platform palette (from pff.spr pal[0..3]: [0]=top, [1]=left, [2]=right)
static const Rgb8 kJavaFallingPalette[4][3] = {
    {{0xfc, 0xfc, 0xfc}, {0xbd, 0xc2, 0xd5}, {0x94, 0x9d, 0xb4}},
    {{0xf5, 0xf3, 0xf9}, {0x7b, 0x81, 0x94}, {0x5a, 0x5d, 0x6a}},
    {{0x7b, 0x81, 0x94}, {0x41, 0x48, 0x52}, {0x29, 0x2c, 0x31}},
    {{0x51, 0x5a, 0x6a}, {0x20, 0x2c, 0x31}, {0x10, 0x18, 0x18}}
};

static const Rgb8 kJavaSwitchColor = {0xae, 0xc3, 0xd0};

// Exact Android switch colors from libcgame.so CGeomCube::RenderAsBg (mode==5) & switch_off.spr:
// Top = #B0B8C4, Left (+Z) = #94A1B4, Right (+X) = #838D9C.
// PC switch.rmdl modulates switch.img (#B0B8C4) by per-vertex colors (Left=0xFF8B95AA, Right=0xFF858FA2).
static const Rgb8 kAndroidSwitchTopColor = {0xb0, 0xb8, 0xc4};
static constexpr uint32_t kPcSwitchLeftVCol       = 0xff8b95aau;
static constexpr uint32_t kPcSwitchRightVCol      = 0xff858fa2u;
static constexpr uint32_t kAndroidSwitchLeftVCol  = 0xffd6dfeau; // #B0B8C4 * #D6DFEA = #94A1B4
static constexpr uint32_t kAndroidSwitchRightVCol = 0xffbec3cbu; // #B0B8C4 * #BEC3CB = #838D9C
// Exact Java switch_off.spr colors: Top = #AEC3D0, Left (+Z) = #90ACBE, Right (+X) = #5A788D.
static constexpr uint32_t kJavaSwitchLeftVCol     = 0xffd3e1e9u; // #AEC3D0 * #D3E1E9 = #90ACBE
static constexpr uint32_t kJavaSwitchRightVCol    = 0xff849dadu; // #AEC3D0 * #849DAD = #5A788D

// Java pastel rainbow_menu (aO) used for Cube::ComputePalette on themes 0..1
static const uint32_t kJavaRainbowMenu[13] = {
    0xfea9b6u, 0xfe9febu, 0xee9dfeu, 0xd3a9feu, 0xb5befeu, 0xa1cffeu, 0x96dafeu,
    0x3df89du, 0x80ff85u, 0xadff5au, 0xeef21cu, 0xffd275u, 0xffbd84u
};

// Exact Android prism 18-color cycle from libcgame.so @ 0x671000
static const Rgb8 kAndroidPrismColors[18] = {
    {0xff, 0xaf, 0x0f}, {0xfc, 0xff, 0x10}, {0xa9, 0xff, 0x11}, {0x61, 0xff, 0x1e},
    {0x33, 0xff, 0x55}, {0x12, 0xff, 0x6c}, {0x12, 0xff, 0xbb}, {0x12, 0xf2, 0xff},
    {0x04, 0xc8, 0xf7}, {0x4f, 0xa1, 0xff}, {0x60, 0x73, 0xff}, {0x84, 0x5f, 0xff},
    {0xad, 0x44, 0xf9}, {0xdc, 0x50, 0xff}, {0xff, 0x50, 0xce}, {0xff, 0x55, 0x94},
    {0xff, 0x55, 0x5a}, {0xff, 0x76, 0x31}
};

// Exact Java prism 9-color shaded & top-face cycles from prism_big.spr (pal[11..19], pal[21..29])
static const Rgb8 kJavaPrismDark[9] = {
    {0xdc, 0x7a, 0xff}, {0xff, 0x78, 0xe2}, {0xff, 0x9b, 0x7d},
    {0xff, 0xc8, 0x3d}, {0xbc, 0xf0, 0x00}, {0x5b, 0xed, 0x18},
    {0x3c, 0xc9, 0xf0}, {0x78, 0xa0, 0xff}, {0xa7, 0x8c, 0xff}
};

static const Rgb8 kJavaPrismTop[9] = {
    {0xf7, 0xe0, 0xff}, {0xff, 0xde, 0xf8}, {0xff, 0xe9, 0xe3},
    {0xff, 0xe5, 0xa3}, {0xea, 0xff, 0x9e}, {0xcb, 0xff, 0xb2},
    {0xbf, 0xf1, 0xff}, {0xd1, 0xdf, 0xff}, {0xe8, 0xe0, 0xff}
};

constexpr uint32_t kTexturesFolderHash = 0x039573F7u;
constexpr uint32_t kRainbowCubeHash    = 0x7D4C829Bu;
constexpr uint32_t kFlickeringStarHash = 0xDBC9C60Au;
constexpr int kTargetTexCount = 14;

// Exact PC rainbowcube.img bottom pastel band (rows 43..63) 13-color cycle
static const Rgb8 kPcHoloSwitchColors[13] = {
    {0xfe, 0xa9, 0xb6}, {0xfe, 0x9f, 0xeb}, {0xee, 0x9d, 0xfe}, {0xd3, 0xa9, 0xfe},
    {0xb5, 0xbe, 0xfe}, {0xa1, 0xcf, 0xfe}, {0x96, 0xda, 0xfe}, {0x3d, 0xf8, 0x9d},
    {0x80, 0xff, 0x85}, {0xad, 0xff, 0x5a}, {0xee, 0xf2, 0x1c}, {0xff, 0xd2, 0x75},
    {0xff, 0xbd, 0x84}
};

// Exact Android holo_switch.spr 8-color cycle (frames 0..7)
static const Rgb8 kAndroidHoloSwitchColors[8] = {
    {0x78, 0xa8, 0xe8}, {0x5c, 0xd2, 0xba}, {0x40, 0xfc, 0x8c}, {0xa8, 0xf5, 0x78},
    {0xfc, 0xc0, 0x60}, {0xfc, 0xa4, 0x98}, {0xfc, 0x88, 0xd0}, {0xba, 0x98, 0xdc}
};

// Exact Java holo_switch.spr 4-color cycle (frames 0..3)
static const Rgb8 kJavaHoloSwitchColors[4] = {
    {0x78, 0xa8, 0xe8}, {0x40, 0xfc, 0x8c}, {0xfc, 0xc0, 0x60}, {0xfc, 0x88, 0xd0}
};

// Android (StarField::DrawStars) & Java (e.aP / a.aQ) theme-independent neutral grayscale stars (#A5A5A5 peak):
// [0] = lit per-level flickering_star (D3DTOP_MODULATE2X 2x -> 2 * 0x52 = 0xA4 ≈ #A5A5A5)
// [1] = unlit skybox Sub[1] stars (D3DTOP_SELECTARG1 1x -> #909090 distant starfield)
static const Rgb8 kMobileJavaStarColors[2] = {
    {0x52, 0x52, 0x52}, {0x90, 0x90, 0x90}
};

enum TargetTexKind : uint8_t {
    TEX_LEVELWALL = 0,
    TEX_PLANET,
    TEX_FALLING_PLATFORM,
    TEX_SWITCH_OPAQUE,
    TEX_SWITCH_30OPACITY
};

struct TargetTexSpec {
    uint32_t      hash0;
    uint16_t      width;
    uint16_t      height;
    TargetTexKind kind;
    uint8_t       themeIdx;
};

static const TargetTexSpec kTargetTexSpecs[kTargetTexCount] = {
    {0xFBC6CF7Bu, 256, 256, TEX_LEVELWALL,        0}, // levelwall_1.img
    {0x6224A97Au, 256, 256, TEX_LEVELWALL,        1}, // levelwall_2.img
    {0xA3AA76BAu, 256, 256, TEX_LEVELWALL,        2}, // levelwall_3.img
    {0x8A916339u, 256, 256, TEX_LEVELWALL,        3}, // levelwall_4.img
    {0x563A09E7u,  64,  64, TEX_PLANET,           0}, // planet_1.img
    {0xD8B50E04u,  64,  64, TEX_PLANET,           1}, // planet_2.img
    {0x141F0E9Au,  64,  64, TEX_PLANET,           2}, // planet_3.img
    {0x1EDA0783u,  64,  64, TEX_PLANET,           3}, // planet_4.img
    {0xC5240908u,  64,  64, TEX_FALLING_PLATFORM, 0}, // fallingplatform_1.img
    {0x96BE528Cu,  64,  64, TEX_FALLING_PLATFORM, 1}, // fallingplatform_2.img
    {0x111899CFu,  64,  64, TEX_FALLING_PLATFORM, 2}, // fallingplatform_3.img
    {0x318AE584u,  64,  64, TEX_FALLING_PLATFORM, 3}, // fallingplatform_4.img
    {0x301C8879u,  64,  64, TEX_SWITCH_OPAQUE,    0}, // switch.img
    {0xB2446CF3u,  64,  64, TEX_SWITCH_30OPACITY, 0}, // switch_30opacity.img
};

static IDirect3DDevice9*  g_cachedDev = nullptr;
static IDirect3DTexture9* g_themeTex[2][kTargetTexCount] = {};
static IDirect3DTexture9* g_javaMovingPlatTex[4] = {};
static IDirect3DTexture9* g_javaBumperTex[4] = {};
static IDirect3DTexture9* g_platEdgeTex[2][4] = {};
static IDirect3DTexture9* g_holoSwitchTex[3] = {};
static IDirect3DTexture9* g_mobileJavaStarTex[2] = {};
static IDirect3DTexture9* g_mobileFallingTex[4][16] = {};
static void*              g_pcLevelWallSp[4][2] = {};
static void*              g_pcPlanetSp[4][2] = {};
static bool               g_inSkyboxStarRender = false;
enum WallDrawTarget : uint8_t {
    WALL_TARGET_TERRAIN     = 0,
    WALL_TARGET_MOVING_PLAT = 1,
    WALL_TARGET_BUMPER      = 2
};

static int            g_mobileFallingBucket    = -1;
static WallDrawTarget g_wallDrawTarget         = WALL_TARGET_TERRAIN;
static bool           g_inMovingPlatEdgeRender = false;
static bool           g_inHoloSwitchRender     = false;

static inline uint32_t PackArgb(uint8_t a, Rgb8 c) {
    return (static_cast<uint32_t>(a) << 24)
         | (static_cast<uint32_t>(c.r) << 16)
         | (static_cast<uint32_t>(c.g) << 8)
         | static_cast<uint32_t>(c.b);
}

static inline uint8_t ScaleByte(uint8_t v, float s) {
    int iv = static_cast<int>(std::lround(static_cast<float>(v) * s));
    return static_cast<uint8_t>(std::clamp(iv, 0, 255));
}

static inline Rgb8 ScaleRgb(Rgb8 c, float s) {
    return {ScaleByte(c.r, s), ScaleByte(c.g, s), ScaleByte(c.b, s)};
}

static inline Rgb8 LerpRgb8(Rgb8 a, Rgb8 b, float t) {
    if (t <= 0.0f) return a;
    if (t >= 1.0f) return b;
    auto ch = [t](uint8_t x, uint8_t y) -> uint8_t {
        int v = static_cast<int>(std::lround(static_cast<float>(x) + static_cast<float>(y - x) * t));
        return static_cast<uint8_t>(std::clamp(v, 0, 255));
    };
    return {ch(a.r, b.r), ch(a.g, b.g), ch(a.b, b.b)};
}

static void FillLevelWallPixels(
    D3DLOCKED_RECT* lr,
    Rgb8 topOdd, Rgb8 topEven,
    Rgb8 leftTop, Rgb8 leftBot,
    Rgb8 rightTop, Rgb8 rightBot
) {
    uint8_t* base = static_cast<uint8_t*>(lr->pBits);
    uint32_t cOdd  = PackArgb(0xffu, topOdd);
    uint32_t cEven = PackArgb(0xffu, topEven);
    for (int y = 0; y < 256; ++y) {
        float t = static_cast<float>(y) / 255.0f;
        uint32_t cLeft  = PackArgb(0xffu, LerpRgb8(leftTop, leftBot, t));
        uint32_t cRight = PackArgb(0xffu, LerpRgb8(rightTop, rightBot, t));
        uint32_t* row = reinterpret_cast<uint32_t*>(base + y * lr->Pitch);
        for (int x = 0; x < 64; ++x)    row[x] = cLeft;
        for (int x = 64; x < 128; ++x)  row[x] = cRight;
        for (int x = 128; x < 192; ++x) row[x] = cOdd;
        for (int x = 192; x < 256; ++x) row[x] = cEven;
    }
}

static IDirect3DTexture9* CreateJavaSolidWallTexture(IDirect3DDevice9* dev, const Rgb8* cols5) {
    IDirect3DTexture9* tex = nullptr;
    HRESULT hr = dev->CreateTexture(256, 256, 1, 0, D3DFMT_A8R8G8B8, D3DPOOL_MANAGED, &tex, nullptr);
    if (FAILED(hr) || tex == nullptr) return nullptr;

    D3DLOCKED_RECT lr{};
    if (SUCCEEDED(tex->LockRect(0, &lr, nullptr, 0)) && lr.pBits != nullptr) {
        FillLevelWallPixels(&lr, cols5[0], cols5[0], cols5[1], cols5[2], cols5[3], cols5[4]);
        tex->UnlockRect(0);
    } else {
        tex->Release();
        return nullptr;
    }
    return tex;
}

static IDirect3DTexture9* CreatePlatEdgeTexture(IDirect3DDevice9* dev, const Rgb8 pal[9][3]) {
    IDirect3DTexture9* tex = nullptr;
    HRESULT hr = dev->CreateTexture(256, 64, 1, 0, D3DFMT_A8R8G8B8, D3DPOOL_MANAGED, &tex, nullptr);
    if (FAILED(hr) || tex == nullptr) return nullptr;

    D3DLOCKED_RECT lr{};
    if (SUCCEEDED(tex->LockRect(0, &lr, nullptr, 0)) && lr.pBits != nullptr) {
        uint8_t* base = static_cast<uint8_t*>(lr.pBits);
        uint32_t rowTop[256];
        uint32_t rowLeft[256];
        uint32_t rowRight[256];
        for (int x = 0; x < 256; ++x) {
            float f = (static_cast<float>(x) / 256.0f) * 9.0f;
            int i0 = static_cast<int>(f) % 9;
            int i1 = (i0 + 1) % 9;
            float frac = f - std::floor(f);
            rowTop[x]   = PackArgb(0xffu, LerpRgb8(pal[i0][0], pal[i1][0], frac));
            rowLeft[x]  = PackArgb(0xffu, LerpRgb8(pal[i0][1], pal[i1][1], frac));
            rowRight[x] = PackArgb(0xffu, LerpRgb8(pal[i0][2], pal[i1][2], frac));
        }
        for (int y = 0; y < 64; ++y) {
            const uint32_t* src = (y < 21) ? rowTop : ((y < 43) ? rowLeft : rowRight);
            std::memcpy(base + y * lr.Pitch, src, sizeof(rowTop));
        }
        tex->UnlockRect(0);
    } else {
        tex->Release();
        return nullptr;
    }
    return tex;
}

static IDirect3DTexture9* CreateHorizontalCycleTexture(
    IDirect3DDevice9* dev, const Rgb8* cols, int count
) {
    if (dev == nullptr || cols == nullptr || count <= 0) return nullptr;
    IDirect3DTexture9* tex = nullptr;
    HRESULT hr = dev->CreateTexture(256, 64, 1, 0, D3DFMT_A8R8G8B8, D3DPOOL_MANAGED, &tex, nullptr);
    if (FAILED(hr) || tex == nullptr) return nullptr;

    D3DLOCKED_RECT lr{};
    if (SUCCEEDED(tex->LockRect(0, &lr, nullptr, 0)) && lr.pBits != nullptr) {
        uint8_t* base = static_cast<uint8_t*>(lr.pBits);
        uint32_t row[256];
        for (int x = 0; x < 256; ++x) {
            float phase = (static_cast<float>(x) / 256.0f) * static_cast<float>(count);
            int i0 = static_cast<int>(phase) % count;
            int i1 = (i0 + 1) % count;
            float frac = phase - std::floor(phase);
            row[x] = PackArgb(0xffu, LerpRgb8(cols[i0], cols[i1], frac));
        }
        for (int y = 0; y < 64; ++y) {
            std::memcpy(base + y * lr.Pitch, row, sizeof(row));
        }
        tex->UnlockRect(0);
    } else {
        tex->Release();
        return nullptr;
    }
    return tex;
}

static IDirect3DTexture9* CreateTintedStarTexture(
    IDirect3DDevice9* dev, IDirect3DTexture9* srcTex, Rgb8 tint
) {
    if (dev == nullptr || srcTex == nullptr) return nullptr;
    D3DSURFACE_DESC desc{};
    if (FAILED(srcTex->GetLevelDesc(0, &desc))) return nullptr;
    if (desc.Format != D3DFMT_A8R8G8B8 || desc.Pool == D3DPOOL_DEFAULT || desc.Width == 0 || desc.Height == 0) {
        return nullptr;
    }

    IDirect3DTexture9* dstTex = nullptr;
    HRESULT hr = dev->CreateTexture(desc.Width, desc.Height, 1, 0, D3DFMT_A8R8G8B8, D3DPOOL_MANAGED, &dstTex, nullptr);
    if (FAILED(hr) || dstTex == nullptr) return nullptr;

    D3DLOCKED_RECT srcLr{};
    D3DLOCKED_RECT dstLr{};
    if (SUCCEEDED(srcTex->LockRect(0, &srcLr, nullptr, D3DLOCK_READONLY)) && srcLr.pBits != nullptr) {
        if (SUCCEEDED(dstTex->LockRect(0, &dstLr, nullptr, 0)) && dstLr.pBits != nullptr) {
            uint32_t rgb = (static_cast<uint32_t>(tint.r) << 16)
                         | (static_cast<uint32_t>(tint.g) << 8)
                         | static_cast<uint32_t>(tint.b);
            const uint8_t* srcBase = static_cast<const uint8_t*>(srcLr.pBits);
            uint8_t* dstBase = static_cast<uint8_t*>(dstLr.pBits);
            for (UINT y = 0; y < desc.Height; ++y) {
                const uint32_t* srcRow = reinterpret_cast<const uint32_t*>(srcBase + y * srcLr.Pitch);
                uint32_t* dstRow = reinterpret_cast<uint32_t*>(dstBase + y * dstLr.Pitch);
                for (UINT x = 0; x < desc.Width; ++x) {
                    dstRow[x] = (srcRow[x] & 0xff000000u) | rgb;
                }
            }
            dstTex->UnlockRect(0);
            srcTex->UnlockRect(0);
            return dstTex;
        }
        srcTex->UnlockRect(0);
    }
    dstTex->Release();
    return nullptr;
}

static void FillThemeTexturePixels(const TargetTexSpec& spec, D3DLOCKED_RECT* lr, bool isJava) {
    const Rgb8* pal = isJava ? kJavaLevelPalette[spec.themeIdx] : kAndroidLevelPalette[spec.themeIdx];
    uint8_t* base = static_cast<uint8_t*>(lr->pBits);

    if (spec.kind == TEX_LEVELWALL) {
        FillLevelWallPixels(lr, pal[0], pal[1], pal[2], pal[3], pal[4], pal[5]);
    } else if (spec.kind == TEX_PLANET) {
        for (int y = 0; y < 64; ++y) {
            float t = static_cast<float>(y) / 63.0f;
            uint32_t cLeft  = PackArgb(0xffu, LerpRgb8(pal[7], pal[8], t));
            uint32_t cRight = PackArgb(0xffu, LerpRgb8(pal[9], pal[10], t));
            uint32_t cTop   = PackArgb(0xffu, pal[6]);
            uint32_t* row = reinterpret_cast<uint32_t*>(base + y * lr->Pitch);
            for (int x = 0; x < 28; ++x)  row[x] = cLeft;
            for (int x = 28; x < 56; ++x) row[x] = cRight;
            for (int x = 56; x < 64; ++x) row[x] = cTop;
        }
    } else if (spec.kind == TEX_FALLING_PLATFORM) {
        Rgb8 cTopRgb   = isJava ? kJavaFallingPalette[spec.themeIdx][0] : ScaleRgb(pal[0], 0.9f);
        Rgb8 cLeftRgb  = isJava ? kJavaFallingPalette[spec.themeIdx][1] : LerpRgb8(pal[2], pal[3], 0.25f);
        Rgb8 cRightRgb = isJava ? kJavaFallingPalette[spec.themeIdx][2] : LerpRgb8(pal[4], pal[5], 0.25f);
        uint32_t cTop   = PackArgb(0xffu, cTopRgb);
        uint32_t cLeft  = PackArgb(0xffu, cLeftRgb);
        uint32_t cRight = PackArgb(0xffu, cRightRgb);
        for (int y = 0; y < 64; ++y) {
            uint32_t* row = reinterpret_cast<uint32_t*>(base + y * lr->Pitch);
            for (int x = 0; x < 64; ++x) {
                row[x] = (x >= 53 || y >= 53) ? ((y > x) ? cLeft : cRight) : cTop;
            }
        }
    } else {
        uint8_t alpha = (spec.kind == TEX_SWITCH_30OPACITY) ? 0x4du : 0xffu;
        Rgb8 sw = isJava ? kJavaSwitchColor : kAndroidSwitchTopColor;
        uint32_t col = PackArgb(alpha, sw);
        for (int y = 0; y < spec.height; ++y) {
            uint32_t* row = reinterpret_cast<uint32_t*>(base + y * lr->Pitch);
            for (int x = 0; x < spec.width; ++x) {
                row[x] = col;
            }
        }
    }
}

static IDirect3DTexture9* CreateThemeTexture(IDirect3DDevice9* dev, const TargetTexSpec& spec, bool isJava) {
    IDirect3DTexture9* tex = nullptr;
    HRESULT hr = dev->CreateTexture(
        spec.width, spec.height, 1, 0, D3DFMT_A8R8G8B8, D3DPOOL_MANAGED, &tex, nullptr
    );
    if (FAILED(hr) || tex == nullptr) return nullptr;

    D3DLOCKED_RECT lr{};
    if (SUCCEEDED(tex->LockRect(0, &lr, nullptr, 0)) && lr.pBits != nullptr) {
        FillThemeTexturePixels(spec, &lr, isJava);
        tex->UnlockRect(0);
    } else {
        tex->Release();
        return nullptr;
    }
    return tex;
}

static IDirect3DTexture9* CreateMobileFallingTexture(IDirect3DDevice9* dev, uint8_t themeIdx, int bucket) {
    if (dev == nullptr || themeIdx >= 4u) return nullptr;
    IDirect3DTexture9* tex = nullptr;
    HRESULT hr = dev->CreateTexture(64, 64, 1, 0, D3DFMT_A8R8G8B8, D3DPOOL_MANAGED, &tex, nullptr);
    if (FAILED(hr) || tex == nullptr) return nullptr;

    D3DLOCKED_RECT lr{};
    if (SUCCEEDED(tex->LockRect(0, &lr, nullptr, 0)) && lr.pBits != nullptr) {
        const Rgb8* pal = kAndroidLevelPalette[themeIdx];
        float t = static_cast<float>(std::clamp(bucket, 0, 15)) / 15.0f;
        uint32_t cTop   = PackArgb(0xffu, ScaleRgb(pal[0], 0.9f));
        uint32_t cLeft  = PackArgb(0xffu, LerpRgb8(pal[2], pal[3], t));
        uint32_t cRight = PackArgb(0xffu, LerpRgb8(pal[4], pal[5], t));
        auto* base = static_cast<uint8_t*>(lr.pBits);
        for (int y = 0; y < 64; ++y) {
            uint32_t* row = reinterpret_cast<uint32_t*>(base + y * lr.Pitch);
            for (int x = 0; x < 64; ++x) {
                row[x] = (x >= 53 || y >= 53) ? ((y > x) ? cLeft : cRight) : cTop;
            }
        }
        tex->UnlockRect(0);
    } else {
        tex->Release();
        return nullptr;
    }
    return tex;
}

static void* GetVanillaThemeD3DTex(void* (&spCache)[4][2], int specBaseIdx, uint8_t themeIdx) {
    if (themeIdx > 3u) return nullptr;
    if (spCache[themeIdx][0] == nullptr) {
        uint32_t resId[2] = {kTargetTexSpecs[specBaseIdx + themeIdx].hash0, kTexturesFolderHash};
        void* tmpSp[2] = {nullptr, nullptr};
        reinterpret_cast<void*(__cdecl*)(void*, const uint32_t*, int, int)>(0x404070)(tmpSp, resId, 0, 0);
        if (tmpSp[0] != nullptr) {
            reinterpret_cast<void*(__thiscall*)(void*, const void*)>(0x4ecfd0)(spCache[themeIdx], tmpSp);
        }
        reinterpret_cast<void(__thiscall*)(void*)>(0x421ff0)(tmpSp);
    }
    uint8_t* texObj = static_cast<uint8_t*>(spCache[themeIdx][0]);
    if (texObj == nullptr) return nullptr;
    return *reinterpret_cast<void**>(texObj + 0x2c);
}

static void* GetVanillaLevelWallD3DTex(uint8_t themeIdx) {
    return GetVanillaThemeD3DTex(g_pcLevelWallSp, 0, themeIdx);
}

static void* GetVanillaPlanetD3DTex(uint8_t themeIdx) {
    return GetVanillaThemeD3DTex(g_pcPlanetSp, 4, themeIdx);
}

static void ReleaseWallSubMeshBuffers();

static void ReleaseCachedTexturesOnDeviceChange(IDirect3DDevice9* d3dDev) {
    if (d3dDev == nullptr || d3dDev == g_cachedDev) return;
    ReleaseWallSubMeshBuffers();
    for (int t = 0; t < 2; ++t) {
        for (int i = 0; i < kTargetTexCount; ++i) {
            if (g_themeTex[t][i] != nullptr) {
                g_themeTex[t][i]->Release();
                g_themeTex[t][i] = nullptr;
            }
        }
        for (int i = 0; i < 4; ++i) {
            if (g_platEdgeTex[t][i] != nullptr) {
                g_platEdgeTex[t][i]->Release();
                g_platEdgeTex[t][i] = nullptr;
            }
        }
    }
    for (int i = 0; i < 4; ++i) {
        if (g_javaMovingPlatTex[i] != nullptr) {
            g_javaMovingPlatTex[i]->Release();
            g_javaMovingPlatTex[i] = nullptr;
        }
        if (g_javaBumperTex[i] != nullptr) {
            g_javaBumperTex[i]->Release();
            g_javaBumperTex[i] = nullptr;
        }
        for (int b = 0; b < 16; ++b) {
            if (g_mobileFallingTex[i][b] != nullptr) {
                g_mobileFallingTex[i][b]->Release();
                g_mobileFallingTex[i][b] = nullptr;
            }
        }
    }
    for (int i = 0; i < 3; ++i) {
        if (g_holoSwitchTex[i] != nullptr) {
            g_holoSwitchTex[i]->Release();
            g_holoSwitchTex[i] = nullptr;
        }
    }
    for (int i = 0; i < 2; ++i) {
        if (g_mobileJavaStarTex[i] != nullptr) {
            g_mobileJavaStarTex[i]->Release();
            g_mobileJavaStarTex[i] = nullptr;
        }
    }
    g_cachedDev = d3dDev;
}

static void* __cdecl ResolveD3DTextureForApply(const uint8_t* texObj, IDirect3DDevice9* d3dDev) {
    if (texObj == nullptr) return nullptr;
    void* defaultTex = *reinterpret_cast<void* const*>(texObj + 0x2c);
    if (d3dDev == nullptr) return defaultTex;
    if (*reinterpret_cast<const uint32_t*>(texObj + 0x08) != kTexturesFolderHash) return defaultTex;

    const CustomThemeSettings eff = GetEffectiveTheme();
    uint32_t hash0 = *reinterpret_cast<const uint32_t*>(texObj + 0x04);
    uint8_t* lvl = GetLevel();
    bool isHolo = (g_inHoloSwitchRender && hash0 == kRainbowCubeHash);
    bool isPlatEdge = (g_inMovingPlatEdgeRender && hash0 == kRainbowCubeHash);
    bool isMobileJavaStar = (eff.stars != 0u && hash0 == kFlickeringStarHash && lvl != nullptr);
    bool isCustom = isPlatEdge || isHolo || isMobileJavaStar;

    int slot = -1;
    if (!isCustom) {
        for (int i = 0; i < kTargetTexCount; ++i) {
            if (kTargetTexSpecs[i].hash0 == hash0) {
                slot = i;
                break;
            }
        }
        if (slot < 0) return defaultTex;
    }

    ReleaseCachedTexturesOnDeviceChange(d3dDev);

    if (isPlatEdge) {
        if (eff.platformBorders == 0u) return defaultTex;
        bool isJavaEdge = (eff.platformBorders == 2u);
        uint8_t themeIdx = (lvl != nullptr) ? (lvl[0x6c] & 3u) : 0u;
        int modeSlot = isJavaEdge ? 1 : 0;
        if (g_platEdgeTex[modeSlot][themeIdx] == nullptr) {
            const Rgb8 (*pal)[3] = isJavaEdge
                ? kJavaPlatEdgePalette[(themeIdx == 3u) ? 1 : 0]
                : kAndroidPlatEdgePalette[themeIdx];
            g_platEdgeTex[modeSlot][themeIdx] = CreatePlatEdgeTexture(d3dDev, pal);
        }
        return g_platEdgeTex[modeSlot][themeIdx] != nullptr
            ? static_cast<void*>(g_platEdgeTex[modeSlot][themeIdx])
            : defaultTex;
    } else if (isHolo) {
        uint8_t mode = (eff.hintTile <= 2u) ? eff.hintTile : 0u;
        if (g_holoSwitchTex[mode] == nullptr) {
            if (mode == 0u) {
                g_holoSwitchTex[mode] = CreateHorizontalCycleTexture(d3dDev, kPcHoloSwitchColors, 13);
            } else if (mode == 1u) {
                g_holoSwitchTex[mode] = CreateHorizontalCycleTexture(d3dDev, kAndroidHoloSwitchColors, 8);
            } else {
                g_holoSwitchTex[mode] = CreateHorizontalCycleTexture(d3dDev, kJavaHoloSwitchColors, 4);
            }
        }
        return g_holoSwitchTex[mode] != nullptr ? static_cast<void*>(g_holoSwitchTex[mode]) : defaultTex;
    } else if (isMobileJavaStar) {
        int idx = g_inSkyboxStarRender ? 1 : 0;
        if (g_mobileJavaStarTex[idx] == nullptr) {
            g_mobileJavaStarTex[idx] = CreateTintedStarTexture(
                d3dDev, reinterpret_cast<IDirect3DTexture9*>(defaultTex), kMobileJavaStarColors[idx]
            );
        }
        return g_mobileJavaStarTex[idx] != nullptr ? static_cast<void*>(g_mobileJavaStarTex[idx]) : defaultTex;
    }

    bool remapPreviewTerrainWall = IsGraphicsPreviewActive()
        && kTargetTexSpecs[slot].kind == TEX_LEVELWALL
        && g_wallDrawTarget == WALL_TARGET_TERRAIN
        && lvl != nullptr;
    bool remapPreviewPlanet = IsGraphicsPreviewActive()
        && kTargetTexSpecs[slot].kind == TEX_PLANET
        && lvl != nullptr;
    if (remapPreviewTerrainWall) {
        slot = static_cast<int>(lvl[0x6c] & 3u);
    } else if (remapPreviewPlanet) {
        slot = 4 + static_cast<int>(lvl[0x6c] & 3u);
    }

    const TargetTexSpec& spec = kTargetTexSpecs[slot];
    uint8_t style = 0;
    if (spec.kind == TEX_LEVELWALL) {
        if (g_wallDrawTarget == WALL_TARGET_MOVING_PLAT) {
            style = eff.movingPlatforms;
        } else if (g_wallDrawTarget == WALL_TARGET_BUMPER) {
            style = eff.bumpers;
        } else {
            style = eff.terrain;
        }
    } else if (spec.kind == TEX_PLANET) {
        style = eff.planets;
    } else if (spec.kind == TEX_FALLING_PLATFORM) {
        style = eff.fallingPlatforms;
    } else {
        style = eff.switches;
    }

    if (style == 0u) {
        if (remapPreviewTerrainWall && spec.themeIdx != 0u) {
            void* pcTex = GetVanillaLevelWallD3DTex(spec.themeIdx);
            if (pcTex != nullptr) return pcTex;
        } else if (remapPreviewPlanet && spec.themeIdx != 0u) {
            void* pcTex = GetVanillaPlanetD3DTex(spec.themeIdx);
            if (pcTex != nullptr) return pcTex;
        }
        return defaultTex;
    }
    bool isJava = (style == 2u);

    if (!isJava && g_mobileFallingBucket >= 0 && spec.kind == TEX_FALLING_PLATFORM) {
        uint8_t themeIdx = spec.themeIdx;
        int b = std::clamp(g_mobileFallingBucket, 0, 15);
        if (g_mobileFallingTex[themeIdx][b] == nullptr) {
            g_mobileFallingTex[themeIdx][b] = CreateMobileFallingTexture(d3dDev, themeIdx, b);
        }
        if (g_mobileFallingTex[themeIdx][b] != nullptr) {
            return static_cast<void*>(g_mobileFallingTex[themeIdx][b]);
        }
    }
    if (isJava && spec.kind == TEX_LEVELWALL) {
        uint8_t themeIdx = spec.themeIdx;
        if (g_wallDrawTarget == WALL_TARGET_MOVING_PLAT) {
            if (g_javaMovingPlatTex[themeIdx] == nullptr) {
                g_javaMovingPlatTex[themeIdx] = CreateJavaSolidWallTexture(d3dDev, kJavaMovingPlatPalette[themeIdx]);
            }
            if (g_javaMovingPlatTex[themeIdx] != nullptr) {
                return static_cast<void*>(g_javaMovingPlatTex[themeIdx]);
            }
        } else if (g_wallDrawTarget == WALL_TARGET_BUMPER) {
            if (g_javaBumperTex[themeIdx] == nullptr) {
                g_javaBumperTex[themeIdx] = CreateJavaSolidWallTexture(d3dDev, kJavaBumperPalette[themeIdx]);
            }
            if (g_javaBumperTex[themeIdx] != nullptr) {
                return static_cast<void*>(g_javaBumperTex[themeIdx]);
            }
        }
    }

    int themeSlot = isJava ? 1 : 0;
    if (g_themeTex[themeSlot][slot] == nullptr) {
        g_themeTex[themeSlot][slot] = CreateThemeTexture(d3dDev, spec, isJava);
    }
    return g_themeTex[themeSlot][slot] != nullptr ? static_cast<void*>(g_themeTex[themeSlot][slot]) : defaultTex;
}

static void __declspec(naked) Hook_TextureApplyLoadTex() {
    // Replaces `call 0x40e6c0; mov ecx, [esi+0x2c]` at 0x40d02a..0x40d031 (8B).
    // Returns eax = IDirect3DDevice9*, ecx = IDirect3DTexture9* (preserves ebx, esi, edi, ebp).
    __asm {
        mov eax, 0x40e6c0
        call eax
        push eax
        push eax
        push esi
        call ResolveD3DTextureForApply
        add esp, 8
        mov ecx, eax
        pop eax
        ret
    }
}

static D3DLIGHT9 g_pcLight0{};
static D3DLIGHT9 g_pcLight1{};
static BOOL      g_pcLight1Enabled = FALSE;
static bool      g_hasPcLight0     = false;
static bool      g_hasPcLight1     = false;

static D3DLIGHT9 MakeThemeLight0Template(const D3DLIGHT9& base, D3DCOLORVALUE diffuse, D3DVECTOR dir) {
    D3DLIGHT9 out = base;
    out.Diffuse   = diffuse;
    out.Direction = dir;
    return out;
}

static void FillWorldStyleLight0(uint8_t style, D3DLIGHT9* light0) {
    if (light0 == nullptr) return;
    if (style == 2u) {
        float c = 194.0f / 255.0f;
        light0->Diffuse   = {c, c, c, 1.0f};
        light0->Direction = {-0.3600000f, -0.7500000f, -0.5548874f};
    } else {
        float c = 205.0f / 255.0f;
        light0->Diffuse   = {c, c, c, 1.0f};
        light0->Direction = {-0.4327311f, -0.7212185f, -0.5409138f};
    }
}

struct ScopedThemeLight {
    IDirect3DDevice9* dev = nullptr;
    D3DLIGHT9 saved0{};
    D3DLIGHT9 saved1{};
    BOOL saved1En = FALSE;
    bool hasSaved0 = false;
    bool hasSaved1 = false;

    void BeginRestorePc() {
        dev = reinterpret_cast<IDirect3DDevice9*(__cdecl*)()>(0x40e6c0)();
        if (dev == nullptr) return;
        if (g_hasPcLight0 && SUCCEEDED(dev->GetLight(0, &saved0))) {
            hasSaved0 = true;
            dev->SetLight(0, &g_pcLight0);
        }
        if (g_hasPcLight1 && SUCCEEDED(dev->GetLight(1, &saved1)) && SUCCEEDED(dev->GetLightEnable(1, &saved1En))) {
            hasSaved1 = true;
            dev->SetLight(1, &g_pcLight1);
            dev->LightEnable(1, g_pcLight1Enabled);
        }
    }

    void BeginSingle(D3DCOLORVALUE diffuse, D3DVECTOR dir) {
        dev = reinterpret_cast<IDirect3DDevice9*(__cdecl*)()>(0x40e6c0)();
        if (dev == nullptr) return;
        if (SUCCEEDED(dev->GetLight(0, &saved0))) {
            hasSaved0 = true;
            D3DLIGHT9 l0 = MakeThemeLight0Template(saved0, diffuse, dir);
            dev->SetLight(0, &l0);
        }
        if (SUCCEEDED(dev->GetLightEnable(1, &saved1En))) {
            hasSaved1 = true;
            dev->LightEnable(1, FALSE);
        }
    }

    void BeginWorldStyle(uint8_t style) {
        if (style == 0u) {
            if (GetEffectiveTheme().playerCube != 0u) {
                BeginRestorePc();
            }
            return;
        }
        dev = reinterpret_cast<IDirect3DDevice9*(__cdecl*)()>(0x40e6c0)();
        if (dev == nullptr) return;
        if (SUCCEEDED(dev->GetLight(0, &saved0))) {
            hasSaved0 = true;
            D3DLIGHT9 l0 = saved0;
            FillWorldStyleLight0(style, &l0);
            dev->SetLight(0, &l0);
        }
        if (SUCCEEDED(dev->GetLightEnable(1, &saved1En))) {
            hasSaved1 = true;
            dev->LightEnable(1, FALSE);
        }
    }

    ~ScopedThemeLight() {
        if (dev == nullptr) return;
        if (hasSaved0) dev->SetLight(0, &saved0);
        if (hasSaved1) {
            if (hasSaved0 && g_hasPcLight1 && saved1En) {
                dev->SetLight(1, &saved1);
            }
            dev->LightEnable(1, saved1En);
        }
    }
};

static void __fastcall Hook_LightApply(uint8_t* light) {
    using OrigFn = void(__thiscall*)(void*);
    auto orig = reinterpret_cast<OrigFn>(0x4e9810);
    if (light == nullptr) {
        orig(light);
        return;
    }

    orig(light);

    IDirect3DDevice9* dev = reinterpret_cast<IDirect3DDevice9*(__cdecl*)()>(0x40e6c0)();
    if (dev == nullptr) return;

    // LightD3D starts at light + 0x3c; D3D light slot index is at LightD3D + 0x68 (= light + 0xa4)
    int32_t d3dIdx = *reinterpret_cast<const int32_t*>(light + 0xa4);
    if (d3dIdx == 0) {
        if (SUCCEEDED(dev->GetLight(0, &g_pcLight0))) {
            g_hasPcLight0 = true;
        }
    } else if (d3dIdx == 1) {
        if (SUCCEEDED(dev->GetLight(1, &g_pcLight1)) && SUCCEEDED(dev->GetLightEnable(1, &g_pcLight1Enabled))) {
            g_hasPcLight1 = true;
        }
    }

    uint8_t playerCubeStyle = GetEffectiveTheme().playerCube;
    if (playerCubeStyle == 0u) return;

    if (d3dIdx == 0) {
        D3DLIGHT9 l0{};
        if (SUCCEEDED(dev->GetLight(0, &l0))) {
            FillWorldStyleLight0(playerCubeStyle, &l0);
            dev->SetLight(0, &l0);
        }
    } else {
        dev->LightEnable(static_cast<DWORD>(d3dIdx), FALSE);
    }
}

static bool         g_prismMatOverride       = false;
static bool         g_anyNormalPrismRendered = false;
static D3DMATERIAL9 g_prismMat{};

static void PreparePrismMaterial(int32_t animTick, uint8_t prismStyle) {
    float visTick = GetVisualEntityTick(GetWorldScreen(), animTick);

    std::memset(&g_prismMat, 0, sizeof(g_prismMat));
    g_prismMat.Diffuse.a = 1.0f;
    g_prismMat.Ambient.a = 1.0f;

    if (prismStyle == 1u) {
        float mPhase = std::fmod(visTick, 18.0f);
        if (mPhase < 0.0f) mPhase += 18.0f;
        int i0 = static_cast<int>(mPhase) % 18;
        int i1 = (i0 + 1) % 18;
        float frac = mPhase - std::floor(mPhase);
        Rgb8 base = LerpRgb8(kAndroidPrismColors[i0], kAndroidPrismColors[i1], frac);
        float diffScale = 80.0f / 205.0f;
        g_prismMat.Diffuse.r  = diffScale;
        g_prismMat.Diffuse.g  = diffScale;
        g_prismMat.Diffuse.b  = diffScale;
        g_prismMat.Emissive.r = static_cast<float>(base.r) / 255.0f;
        g_prismMat.Emissive.g = static_cast<float>(base.g) / 255.0f;
        g_prismMat.Emissive.b = static_cast<float>(base.b) / 255.0f;
    } else {
        float phase = std::fmod(visTick / 1.35f, 9.0f);
        if (phase < 0.0f) phase += 9.0f;
        int i0 = static_cast<int>(phase) % 9;
        int i1 = (i0 + 1) % 9;
        float frac = phase - std::floor(phase);

        float dr = (static_cast<float>(kJavaPrismDark[i0].r) + static_cast<float>(kJavaPrismDark[i1].r - kJavaPrismDark[i0].r) * frac) / 255.0f;
        float dg = (static_cast<float>(kJavaPrismDark[i0].g) + static_cast<float>(kJavaPrismDark[i1].g - kJavaPrismDark[i0].g) * frac) / 255.0f;
        float db = (static_cast<float>(kJavaPrismDark[i0].b) + static_cast<float>(kJavaPrismDark[i1].b - kJavaPrismDark[i0].b) * frac) / 255.0f;

        float tr = (static_cast<float>(kJavaPrismTop[i0].r) + static_cast<float>(kJavaPrismTop[i1].r - kJavaPrismTop[i0].r) * frac) / 255.0f;
        float tg = (static_cast<float>(kJavaPrismTop[i0].g) + static_cast<float>(kJavaPrismTop[i1].g - kJavaPrismTop[i0].g) * frac) / 255.0f;
        float tb = (static_cast<float>(kJavaPrismTop[i0].b) + static_cast<float>(kJavaPrismTop[i1].b - kJavaPrismTop[i0].b) * frac) / 255.0f;

        float topLight = 0.8700000f;
        g_prismMat.Diffuse.r  = (std::max)(0.0f, (tr - dr) / topLight);
        g_prismMat.Diffuse.g  = (std::max)(0.0f, (tg - dg) / topLight);
        g_prismMat.Diffuse.b  = (std::max)(0.0f, (tb - db) / topLight);
        g_prismMat.Emissive.r = dr;
        g_prismMat.Emissive.g = dg;
        g_prismMat.Emissive.b = db;
    }
}

static void __fastcall Hook_PrismRender(uint8_t* prism) {
    using OrigFn = void(__thiscall*)(void*);
    auto orig = reinterpret_cast<OrigFn>(0x487800);
    MotionBlurEntityScope mbScope(prism, true);
    const CustomThemeSettings eff = GetEffectiveTheme();
    if (eff.prisms == 0u || prism == nullptr || *reinterpret_cast<void* const*>(prism + 0x24) != nullptr) {
        ScopedThemeLight lightGuard;
        if (eff.prisms == 0u && eff.playerCube != 0u) {
            lightGuard.BeginRestorePc();
        }
        if (prism != nullptr && *reinterpret_cast<void* const*>(prism + 0x24) == nullptr) {
            int32_t origTick = *reinterpret_cast<int32_t*>(prism + 0x14);
            *reinterpret_cast<int32_t*>(prism + 0x14) = origTick + static_cast<int32_t>(std::floor(GetPauseExtraTicks()));
            orig(prism);
            *reinterpret_cast<int32_t*>(prism + 0x14) = origTick;
        } else {
            orig(prism);
        }
        return;
    }

    int32_t animTick = *reinterpret_cast<const int32_t*>(prism + 0x14);
    PreparePrismMaterial(animTick, eff.prisms);
    g_prismMatOverride = true;
    g_anyNormalPrismRendered = true;
    {
        ScopedThemeLight keyLight;
        if (eff.prisms == 2u) {
            keyLight.BeginSingle({1.0f, 1.0f, 1.0f, 1.0f}, {0.2500000f, -0.8700000f, -0.4249706f});
        } else {
            keyLight.BeginWorldStyle(1u);
        }
        orig(prism);
    }
    g_prismMatOverride = false;
}

static void __fastcall Hook_PrismRenderTransparents(void* renderer) {
    using OrigFn = void(__thiscall*)(void*);
    auto orig = reinterpret_cast<OrigFn>(0x407410);
    const CustomThemeSettings eff = GetEffectiveTheme();
    uint8_t* sm = GetScreenMgr();
    bool inDebrief = (sm != nullptr && *reinterpret_cast<const uint32_t*>(sm + 0x50) == 0x13u);
    bool overrideMat = (eff.prisms != 0u && g_anyNormalPrismRendered && !inDebrief);
    if (overrideMat) {
        g_prismMatOverride = true;
    }
    {
        ScopedThemeLight keyLight;
        if (overrideMat) {
            if (eff.prisms == 2u) {
                keyLight.BeginSingle({1.0f, 1.0f, 1.0f, 1.0f}, {0.2500000f, -0.8700000f, -0.4249706f});
            } else {
                keyLight.BeginWorldStyle(1u);
            }
        } else if (eff.prisms == 0u && eff.playerCube != 0u) {
            keyLight.BeginRestorePc();
        }
        orig(renderer);
    }
    g_prismMatOverride = false;
    g_anyNormalPrismRendered = false;
}

static const D3DMATERIAL9* __cdecl SelectPrismD3DMaterial(const uint8_t* matObj) {
    return g_prismMatOverride ? &g_prismMat
                              : reinterpret_cast<const D3DMATERIAL9*>(matObj + 0x60);
}

static void __declspec(naked) Hook_MaterialLoadD3DMat() {
    // Replaces `call 0x40e6c0; mov ecx, [eax]; lea edx, [esi+0x60]` at 0x437289..0x437292 (10B).
    // Returns eax = IDirect3DDevice9*, ecx = [eax], edx = D3DMATERIAL9* (preserves ebx, esi, edi, ebp).
    __asm {
        mov eax, 0x40e6c0
        call eax
        push eax
        push esi
        call SelectPrismD3DMaterial
        add esp, 4
        mov edx, eax
        pop eax
        mov ecx, dword ptr [eax]
        ret
    }
}

static const uint32_t* __cdecl SelectCubePaletteTable_Impl(int theme) {
    if (GetEffectiveTheme().playerCube == 2u) {
        return (theme >= 0 && theme <= 1)
            ? kJavaRainbowMenu
            : reinterpret_cast<const uint32_t*>(0x589b50);
    }
    return (theme == 3)
        ? reinterpret_cast<const uint32_t*>(0x589b84)
        : reinterpret_cast<const uint32_t*>(0x589b50);
}

static void __declspec(naked) Hook_SelectCubePaletteTable() {
    // Replaces table selection at 0x48b98c..0x48b99e (19B) inside Cube::ComputePalette.
    // Preserves ebx (theme), esi, edi, ebp; writes selected table ptr into [ebp-0x10].
    __asm {
        push ebx
        call SelectCubePaletteTable_Impl
        add esp, 4
        mov dword ptr [ebp - 0x10], eax
        ret
    }
}

static int g_javaCubeDeltaTopRight[3] = {55, 55, 55};
static uint32_t g_rawCubePal15 = 0xffffffu;

static void __cdecl Hook_ComputeCubePalette(int theme) {
    reinterpret_cast<void(__cdecl*)(int)>(0x48b980)(theme);
    uint32_t* pal = reinterpret_cast<uint32_t*>(0x5f9110);
    g_rawCubePal15 = pal[15];
    const CustomThemeSettings eff = GetEffectiveTheme();
    if (eff.playerCube == 2u || eff.darkCube == 2u || eff.hintGhost == 2u) {
        uint8_t* ws = *reinterpret_cast<uint8_t**>(0x5f9064);
        bool isRainbow = (ws != nullptr && ws[0xb5] != 0);
        int t = (theme >= 0 && theme <= 3) ? theme : 2;
        // Exact Java a.e() / e.f() offsets for 0.spr Frame 0 (Top=am[8], Left=am[11], Right=am[14])
        static const int kJavaMid[4]        = { 9,  8, 11, 10};
        static const int kJavaDeltaTop[4]   = { 5,  0, 27, 18};
        static const int kJavaDeltaRight[4] = {-50, -60, -36, -40};

        uint32_t midCol = pal[isRainbow ? 11 : kJavaMid[t]];
        int mr = static_cast<int>((midCol >> 16) & 0xffu);
        int mg = static_cast<int>((midCol >> 8) & 0xffu);
        int mb = static_cast<int>(midCol & 0xffu);

        int dTop   = isRainbow ? 27  : kJavaDeltaTop[t];
        int dRight = isRainbow ? -42 : kJavaDeltaRight[t];

        int rr = std::clamp(mr + dRight, 0, 255);
        int rg = std::clamp(mg + dRight, 0, 255);
        int rb = std::clamp(mb + dRight, 0, 255);

        if (eff.playerCube == 2u) {
            pal[15] = (static_cast<uint32_t>(rr) << 16)
                    | (static_cast<uint32_t>(rg) << 8)
                    | static_cast<uint32_t>(rb);
        }

        // Preserve full Top-to-Right contrast using unclamped target Top delta vs clamped Right base
        g_javaCubeDeltaTopRight[0] = (std::max)(0, mr + dTop - rr);
        g_javaCubeDeltaTopRight[1] = (std::max)(0, mg + dTop - rg);
        g_javaCubeDeltaTopRight[2] = (std::max)(0, mb + dTop - rb);
    }
}

static int GetLevelHeightTiles() {
    uint8_t* lvl = GetLevel();
    if (lvl == nullptr) return 4;
    uint8_t h = lvl[0x70];
    return (h >= 1) ? static_cast<int>(h) : 4;
}

static bool IsLevelWallHash(uint32_t hash0) {
    for (int i = 0; i < 4; ++i) {
        if (kTargetTexSpecs[i].hash0 == hash0) return true;
    }
    return false;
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

static void ReleaseWallSubMeshBuffers() {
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
    for (uint32_t vi = 0; vi < numVerts; ++vi) {
        const float* p = reinterpret_cast<const float*>(verts.data() + vi * entry.stride);
        entry.cleanPos[vi * 3u + 0u] = p[0];
        entry.cleanPos[vi * 3u + 1u] = p[1];
        entry.cleanPos[vi * 3u + 2u] = p[2];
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
    std::vector<Saved> swapped;

    explicit ScopedWallCleanSwap(std::vector<CachedWallSubMesh>& meshes) {
        swapped.reserve(meshes.size());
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
        for (const auto& sv : swapped) {
            *reinterpret_cast<IDirect3DVertexBuffer9**>(sv.sm + 0xa0) = sv.vb;
            *reinterpret_cast<IDirect3DIndexBuffer9**>(sv.sm + 0xa4)  = sv.ib;
            *reinterpret_cast<uint32_t*>(sv.sm + 0x9c)                = sv.primCount;
            *reinterpret_cast<const void**>(sv.sm + 0x10)             = sv.posBegin;
            *reinterpret_cast<const void**>(sv.sm + 0x14)             = sv.posEnd;
        }
    }
};

struct PreviewPlanetVert {
    float x, y, z, u, v;
};

static IDirect3DTexture9* GetPreviewPlanetD3DTex(IDirect3DDevice9* dev, uint8_t themeIdx, uint8_t planetStyle) {
    themeIdx &= 3u;
    ReleaseCachedTexturesOnDeviceChange(dev);
    if (planetStyle == 0u) {
        return reinterpret_cast<IDirect3DTexture9*>(GetVanillaPlanetD3DTex(themeIdx));
    }
    bool isJava = (planetStyle == 2u);
    int tSlot = isJava ? 1 : 0;
    int texSlot = 4 + static_cast<int>(themeIdx);
    if (g_themeTex[tSlot][texSlot] == nullptr) {
        g_themeTex[tSlot][texSlot] = CreateThemeTexture(dev, kTargetTexSpecs[texSlot], isJava);
    }
    return g_themeTex[tSlot][texSlot];
}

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

    std::vector<PreviewPlanetVert> verts;
    verts.reserve(7 * 18);
    for (const auto& p : kTopPlanets) {
        AddPreviewPlanetBox(verts, p.cx, p.topY, p.cz, p.halfW, p.height);
    }

    ScopedPreviewPlanetD3DState guard(dev, tex);
    dev->DrawPrimitiveUP(
        D3DPT_TRIANGLELIST, static_cast<UINT>(verts.size() / 3u), verts.data(), sizeof(PreviewPlanetVert)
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
    std::vector<CachedWallSubMesh> live;
    CollectLevelWallSubMeshes(model, model, live);

    bool cacheValid = (model == s_cachedLevelModel)
                   && (heightTiles == s_cachedHeightTiles)
                   && (live.size() == s_wallSubMeshes.size());
    if (cacheValid) {
        for (size_t i = 0; i < live.size(); ++i) {
            if (live[i].sm != s_wallSubMeshes[i].sm
                || live[i].vb != s_wallSubMeshes[i].vb
                || live[i].numVerts != s_wallSubMeshes[i].numVerts) {
                cacheValid = false;
                break;
            }
        }
    }

    if (!cacheValid) {
        ReleaseWallSubMeshBuffers();
        s_wallSubMeshes = std::move(live);
        BuildCleanWallSubMeshes(dev, s_wallSubMeshes);
        for (auto& entry : s_wallSubMeshes) {
            IDirect3DVertexBuffer9* activeVb = entry.ActiveVb();
            uint32_t activeNumVerts = entry.ActiveNumVerts();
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

static void __cdecl Hook_SetHeightUV(void* model, int y) {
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

static bool IsLevelCellSolidOrBumper(const uint8_t* lvl, int gx, int layer, int gz) {
    if (lvl == nullptr) return false;
    int sizeX = static_cast<int>(*reinterpret_cast<const int16_t*>(lvl + 0x72));
    int sizeZ = static_cast<int>(*reinterpret_cast<const int16_t*>(lvl + 0x74));
    int heightTiles = static_cast<int>(lvl[0x70]);
    if (gx >= 0 && gx < sizeX && gz >= 0 && gz < sizeZ && layer >= 1 && layer <= heightTiles) {
        uint8_t* const* grid = *reinterpret_cast<uint8_t* const* const*>(lvl + 0x58);
        if (grid != nullptr && grid[layer] != nullptr && grid[layer][gz * sizeX + gx] != 0u) {
            return true;
        }
    }
    int16_t bumperCount = *reinterpret_cast<const int16_t*>(lvl + 0x0c);
    uint8_t* const* bumpers = *reinterpret_cast<uint8_t* const* const*>(lvl + 0x10);
    if (bumperCount > 0 && bumpers != nullptr) {
        int wantX = gx * 30;
        int wantZ = gz * 30;
        int wantY = (layer - 1) * 30;
        for (int i = 0; i < bumperCount; ++i) {
            const uint8_t* b = bumpers[i];
            if (b == nullptr) continue;
            if (*reinterpret_cast<const int32_t*>(b + 0x08) == wantX
                && *reinterpret_cast<const int32_t*>(b + 0x0c) == wantZ
                && *reinterpret_cast<const int32_t*>(b + 0x10) == wantY) {
                return true;
            }
        }
    }
    return false;
}

static AxisPad6 ComputeBumperSidePad(const uint8_t* lvl, const uint8_t* bumper, int sideIdx) {
    AxisPad6 p{};
    if (lvl == nullptr || bumper == nullptr) return p;
    int gx    = *reinterpret_cast<const int32_t*>(bumper + 0x08) / 30;
    int gz    = *reinterpret_cast<const int32_t*>(bumper + 0x0c) / 30;
    int layer = *reinterpret_cast<const int32_t*>(bumper + 0x10) / 30 + 1;
    bool solidAbove = IsLevelCellSolidOrBumper(lvl, gx, layer + 1, gz);
    bool solidBelow = IsLevelCellSolidOrBumper(lvl, gx, layer - 1, gz);
    if (sideIdx == 0 || sideIdx == 1) {
        int outX = (sideIdx == 1) ? (gx + 1) : (gx - 1);
        p.posY = solidAbove ? kCutoutSeamPad : 0.0f;
        p.negY = (solidBelow || IsLevelCellSolidOrBumper(lvl, outX, layer - 1, gz)) ? kCutoutSeamPad : 0.0f;
        p.posZ = IsLevelCellSolidOrBumper(lvl, gx, layer, gz + 1) ? kCutoutSeamPad : 0.0f;
        p.negZ = IsLevelCellSolidOrBumper(lvl, gx, layer, gz - 1) ? kCutoutSeamPad : 0.0f;
    } else if (sideIdx == 2 || sideIdx == 3) {
        int outZ = (sideIdx == 2) ? (gz + 1) : (gz - 1);
        p.posY = solidAbove ? kCutoutSeamPad : 0.0f;
        p.negY = (solidBelow || IsLevelCellSolidOrBumper(lvl, gx, layer - 1, outZ)) ? kCutoutSeamPad : 0.0f;
        p.posX = IsLevelCellSolidOrBumper(lvl, gx + 1, layer, gz) ? kCutoutSeamPad : 0.0f;
        p.negX = IsLevelCellSolidOrBumper(lvl, gx - 1, layer, gz) ? kCutoutSeamPad : 0.0f;
    }
    return p;
}

static AxisPad6 ComputeBumperRoofPad(const uint8_t* lvl, const uint8_t* bumper) {
    AxisPad6 p{};
    if (lvl == nullptr || bumper == nullptr) return p;
    int gx    = *reinterpret_cast<const int32_t*>(bumper + 0x08) / 30;
    int gz    = *reinterpret_cast<const int32_t*>(bumper + 0x0c) / 30;
    int layer = *reinterpret_cast<const int32_t*>(bumper + 0x10) / 30 + 1;
    p.negX = (IsLevelCellSolidOrBumper(lvl, gx - 1, layer, gz)
           || IsLevelCellSolidOrBumper(lvl, gx - 1, layer + 1, gz)) ? kCutoutSeamPad : 0.0f;
    p.posX = (IsLevelCellSolidOrBumper(lvl, gx + 1, layer, gz)
           || IsLevelCellSolidOrBumper(lvl, gx + 1, layer + 1, gz)) ? kCutoutSeamPad : 0.0f;
    p.negZ = (IsLevelCellSolidOrBumper(lvl, gx, layer, gz - 1)
           || IsLevelCellSolidOrBumper(lvl, gx, layer + 1, gz - 1)) ? kCutoutSeamPad : 0.0f;
    p.posZ = (IsLevelCellSolidOrBumper(lvl, gx, layer, gz + 1)
           || IsLevelCellSolidOrBumper(lvl, gx, layer + 1, gz + 1)) ? kCutoutSeamPad : 0.0f;
    return p;
}

static void BeginParkedMovingPlatPad(ScopedWorldBoxPad& pad, const uint8_t* plat, int32_t state) {
    if (plat == nullptr || state < 0 || state > 1) return;
    const uint8_t* mpBody = *reinterpret_cast<const uint8_t* const*>(plat + state * 8 + 0x50);
    uint8_t* lvl = GetLevel();
    if (mpBody == nullptr || lvl == nullptr) return;

    float cx = *reinterpret_cast<const float*>(mpBody + 0x30);
    float cy = *reinterpret_cast<const float*>(mpBody + 0x34);
    float cz = *reinterpret_cast<const float*>(mpBody + 0x38);
    float sx = std::fabs(*reinterpret_cast<const float*>(mpBody + 0x48));
    float sy = std::fabs(*reinterpret_cast<const float*>(mpBody + 0x4c));
    float sz = std::fabs(*reinterpret_cast<const float*>(mpBody + 0x50));
    if (sx < 1.0f || sy < 1.0f || sz < 1.0f) return;

    int gx    = static_cast<int>(std::lround((cx - 15.0f) / 30.0f));
    int layer = static_cast<int>(std::lround((cy - 15.0f) / 30.0f)) + 1;
    int gz    = static_cast<int>(std::lround((cz - 15.0f) / 30.0f));
    bool aligned = std::fabs(cx - (static_cast<float>(gx) * 30.0f + 15.0f)) < 0.05f
                && std::fabs(cy - (static_cast<float>(layer - 1) * 30.0f + 15.0f)) < 0.05f
                && std::fabs(cz - (static_cast<float>(gz) * 30.0f + 15.0f)) < 0.05f;
    if (!aligned) return;

    int32_t sizeKind = *reinterpret_cast<const int32_t*>(plat + 0x44);
    AxisPad6 pp{};
    pp.negX = IsLevelCellSolidOrBumper(lvl, gx - 1, layer, gz) ? kCutoutSeamPad : 0.0f;
    pp.posX = IsLevelCellSolidOrBumper(lvl, gx + 1, layer, gz) ? kCutoutSeamPad : 0.0f;
    pp.negZ = IsLevelCellSolidOrBumper(lvl, gx, layer, gz - 1) ? kCutoutSeamPad : 0.0f;
    pp.posZ = IsLevelCellSolidOrBumper(lvl, gx, layer, gz + 1) ? kCutoutSeamPad : 0.0f;
    pp.posY = IsLevelCellSolidOrBumper(lvl, gx, layer + 1, gz) ? kCutoutSeamPad : 0.0f;
    pp.negY = (sizeKind != 0 && IsLevelCellSolidOrBumper(lvl, gx, layer - 1, gz)) ? kCutoutSeamPad : 0.0f;
    float y0 = (sizeKind == 0) ? cy : (cy - 0.5f * sy);
    float y1 = cy + 0.5f * sy;
    pad.Begin(cx - 0.5f * sx, cx + 0.5f * sx, y0, y1, cz - 0.5f * sz, cz + 0.5f * sz, pp);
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

    // Always flush tcache[0] even if styles match: Java/themed bumpers use distinct D3D9 textures
    // on the same engine Texture* (levelwall_<t+1>.img).
    OnColorThemeChanged();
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
    OnColorThemeChanged();

    if (bumperStyle != 0u && renderer != nullptr) {
        reinterpret_cast<SetLightingFn>(0x405e40)(renderer, 1);
    }

    RenderSmoothBumperRoofFlash(bumper, animSt, bumperStyle);
}

struct CachedPlatEdgeSubMesh {
    IDirect3DVertexBuffer9* vb = nullptr;
    uint32_t numVerts = 0;
    uint32_t stride = 0;
    uint32_t uvOff = 0;
    bool appliedCustom = false;
    std::vector<uint8_t> faceKind; // 0=top, 1=left (+Z), 2=right (+X)
    std::vector<float> origU;
    std::vector<float> origV;
};

static IDirect3DDevice9* s_platEdgeCacheDev = nullptr;
static bool s_anyPlatEdgeVbModified = false;
static std::vector<CachedPlatEdgeSubMesh> s_platEdgeSubMeshes;

static void ReadPlatEdgeSubMeshData(CachedPlatEdgeSubMesh& info, const uint8_t* basePtr) {
    info.faceKind.resize(info.numVerts, 0);
    info.origU.resize(info.numVerts);
    info.origV.resize(info.numVerts);
    for (uint32_t i = 0; i < info.numVerts; ++i) {
        const uint8_t* vptr = basePtr + i * info.stride;
        info.origU[i] = *reinterpret_cast<const float*>(vptr + info.uvOff);
        info.origV[i] = *reinterpret_cast<const float*>(vptr + info.uvOff + 4u);
    }
    for (uint32_t t = 0; t + 2 < info.numVerts; t += 3) {
        bool allTop = true;
        bool allLeft = true;
        bool allRight = true;
        for (uint32_t k = 0; k < 3; ++k) {
            const uint8_t* vptr = basePtr + (t + k) * info.stride;
            float vx = *reinterpret_cast<const float*>(vptr + 0u);
            float vy = *reinterpret_cast<const float*>(vptr + 4u);
            float vz = *reinterpret_cast<const float*>(vptr + 8u);
            if (std::fabs(vy - 0.5f) >= 1e-3f) allTop = false;
            if (std::fabs(vz - 0.5f) >= 1e-3f) allLeft = false;
            if (std::fabs(vx - 0.5f) >= 1e-3f) allRight = false;
        }
        uint8_t kind = allTop ? 0u : (allLeft ? 1u : (allRight ? 2u : 0u));
        info.faceKind[t]     = kind;
        info.faceKind[t + 1] = kind;
        info.faceKind[t + 2] = kind;
    }
}

static void SyncMovingPlatEdgeUVs(uint8_t* nodePtr, bool customTheme) {
    if (nodePtr == nullptr) return;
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
                        if (h1 == kTexturesFolderHash && h0 == kRainbowCubeHash) {
                            auto* vb = *reinterpret_cast<IDirect3DVertexBuffer9**>(sm + 0xa0);
                            uint32_t flags  = *reinterpret_cast<const uint32_t*>(sm + 0x80);
                            uint32_t stride = *reinterpret_cast<const uint32_t*>(sm + 0x84);
                            const uint8_t* p0 = *reinterpret_cast<const uint8_t* const*>(sm + 0x10);
                            const uint8_t* p1 = *reinterpret_cast<const uint8_t* const*>(sm + 0x14);
                            uint32_t numVerts = (p1 > p0) ? static_cast<uint32_t>((p1 - p0) / 12) : 0;
                            uint32_t uvOff = 12u + ((flags & 1u) ? 12u : 0u) + ((flags & 2u) ? 4u : 0u);
                            if (vb != nullptr && numVerts >= 3 && (numVerts % 3u) == 0 && (flags & 4u) != 0 && uvOff + 8u <= stride) {
                                CachedPlatEdgeSubMesh* entry = nullptr;
                                for (auto& cached : s_platEdgeSubMeshes) {
                                    if (cached.vb == vb && cached.numVerts == numVerts) {
                                        entry = &cached;
                                        break;
                                    }
                                }
                                if (entry == nullptr) {
                                    void* ptr = nullptr;
                                    if (SUCCEEDED(vb->Lock(0, 0, &ptr, D3DLOCK_READONLY)) && ptr != nullptr) {
                                        CachedPlatEdgeSubMesh info;
                                        info.vb = vb;
                                        info.numVerts = numVerts;
                                        info.stride = stride;
                                        info.uvOff = uvOff;
                                        ReadPlatEdgeSubMeshData(info, static_cast<const uint8_t*>(ptr));
                                        if (info.origU[0] < 0.005f) {
                                            info.appliedCustom = true;
                                            s_anyPlatEdgeVbModified = true;
                                        }
                                        vb->Unlock();
                                        s_platEdgeSubMeshes.push_back(std::move(info));
                                        entry = &s_platEdgeSubMeshes.back();
                                    }
                                }
                                if (entry != nullptr && entry->appliedCustom != customTheme) {
                                    void* ptr = nullptr;
                                    if (SUCCEEDED(entry->vb->Lock(0, 0, &ptr, 0)) && ptr != nullptr) {
                                        uint8_t* basePtr = static_cast<uint8_t*>(ptr);
                                        for (uint32_t i = 0; i < entry->numVerts; ++i) {
                                            float outU = entry->origU[i];
                                            float outV = entry->origV[i];
                                            if (customTheme) {
                                                uint8_t kind = entry->faceKind[i];
                                                outU = 0.5f / 256.0f;
                                                outV = (kind == 0u) ? 0.16f : ((kind == 1u) ? 0.50f : 0.84f);
                                            }
                                            *reinterpret_cast<float*>(basePtr + i * entry->stride + entry->uvOff)      = outU;
                                            *reinterpret_cast<float*>(basePtr + i * entry->stride + entry->uvOff + 4u) = outV;
                                        }
                                        entry->vb->Unlock();
                                        entry->appliedCustom = customTheme;
                                        if (customTheme) {
                                            s_anyPlatEdgeVbModified = true;
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
                sm += 0xa8;
            }
        }
        SyncMovingPlatEdgeUVs(node + 0xec, customTheme);
        node = *reinterpret_cast<uint8_t**>(node + 0xf4);
    }
}

struct MovingPlatDepthPlan {
    bool skip = false;
    uint8_t layer = 0;
};

struct MovingPlatEntry {
    uint16_t index = 0;
    uint8_t valid = 0;
    uint8_t state = 0;
    int32_t sizeKind = 0;
    float x = 0.0f, y = 0.0f, z = 0.0f;
    float sx = 0.0f, sy = 0.0f, sz = 0.0f;
    float hx = 0.0f, hy = 0.0f, hz = 0.0f;
};

static std::vector<MovingPlatDepthPlan> s_mpDepthPlan;
static std::vector<MovingPlatEntry>     s_mpEntries;
static std::vector<uint16_t>            s_mpOrder;
static std::vector<uint16_t>            s_mpKept;
static uint8_t*                         s_mpPlanLevel = nullptr;
static int                              s_mpRenderCursor = 0;

static void PrepareMovingPlatformDepthPlan(uint8_t* lvl) {
    int16_t count = *reinterpret_cast<const int16_t*>(lvl + 0x04);
    uint8_t** arr = *reinterpret_cast<uint8_t***>(lvl + 0x08);
    if (count <= 0 || arr == nullptr) {
        s_mpDepthPlan.clear();
        s_mpPlanLevel = lvl;
        s_mpRenderCursor = 0;
        return;
    }

    const size_t n = static_cast<size_t>(count);
    s_mpDepthPlan.assign(n, MovingPlatDepthPlan{});
    s_mpEntries.resize(n);
    s_mpOrder.resize(n);
    s_mpKept.clear();
    if (s_mpKept.capacity() < n) {
        s_mpKept.reserve(n);
    }

    for (int i = 0; i < count; ++i) {
        const size_t idx = static_cast<size_t>(i);
        s_mpOrder[idx] = static_cast<uint16_t>(i);
        MovingPlatEntry& e = s_mpEntries[idx];
        e = MovingPlatEntry{};
        e.index = static_cast<uint16_t>(i);

        uint8_t* plat = arr[i];
        if (plat == nullptr) continue;
        int32_t st = *reinterpret_cast<const int32_t*>(plat + 0x6c);
        if (st != 0 && st != 1) continue;
        const uint8_t* bodyModel = *reinterpret_cast<const uint8_t* const*>(plat + st * 8 + 0x50);
        if (bodyModel == nullptr) continue;

        e.valid = 1;
        e.state = static_cast<uint8_t>(st);
        e.sizeKind = *reinterpret_cast<const int32_t*>(plat + 0x44);
        e.x = *reinterpret_cast<const float*>(bodyModel + 0x30);
        e.y = *reinterpret_cast<const float*>(bodyModel + 0x34);
        e.z = *reinterpret_cast<const float*>(bodyModel + 0x38);
        e.sx = *reinterpret_cast<const float*>(bodyModel + 0x48);
        e.sy = *reinterpret_cast<const float*>(bodyModel + 0x4c);
        e.sz = *reinterpret_cast<const float*>(bodyModel + 0x50);
        e.hx = std::fabs(e.sx) * 0.5f;
        e.hy = std::fabs(e.sy) * 0.5f;
        e.hz = std::fabs(e.sz) * 0.5f;
    }

    // Active platforms (rainbow edges) take visual precedence over inactive ones, then earlier index.
    std::sort(s_mpOrder.begin(), s_mpOrder.end(), [](uint16_t a, uint16_t b) {
        const uint8_t sa = s_mpEntries[a].state;
        const uint8_t sb = s_mpEntries[b].state;
        if (sa != sb) return sa > sb;
        return a < b;
    });

    for (uint16_t idx : s_mpOrder) {
        const MovingPlatEntry& a = s_mpEntries[idx];
        if (!a.valid) continue;

        bool skip = false;
        uint32_t usedMask = 0;
        for (uint16_t prev : s_mpKept) {
            const MovingPlatEntry& b = s_mpEntries[prev];
            float dx = std::fabs(a.x - b.x);
            if (dx >= (a.hx + b.hx) - 0.05f) continue;
            float dy = std::fabs(a.y - b.y);
            if (dy >= (a.hy + b.hy) - 0.05f) continue;
            float dz = std::fabs(a.z - b.z);
            if (dz >= (a.hz + b.hz) - 0.05f) continue;

            if (dx < 0.05f && dy < 0.05f && dz < 0.05f
                && a.sizeKind == b.sizeKind
                && std::fabs(a.sx - b.sx) < 0.05f
                && std::fabs(a.sy - b.sy) < 0.05f
                && std::fabs(a.sz - b.sz) < 0.05f) {
                skip = true;
                break;
            }
            usedMask |= (1u << s_mpDepthPlan[prev].layer);
        }

        if (skip) {
            s_mpDepthPlan[idx].skip = true;
            continue;
        }

        uint8_t layer = 0;
        while (layer < kMaxOverlapLayer && (usedMask & (1u << layer)) != 0u) {
            ++layer;
        }
        s_mpDepthPlan[idx].layer = layer;
        s_mpKept.push_back(idx);
    }

    s_mpPlanLevel = lvl;
    s_mpRenderCursor = 0;
}

static MovingPlatDepthPlan ResolveMovingPlatformDepthPlan(uint8_t* plat) {
    uint8_t* lvl = GetLevel();
    if (lvl == nullptr || plat == nullptr) return {};
    int16_t count = *reinterpret_cast<const int16_t*>(lvl + 0x04);
    uint8_t** arr = *reinterpret_cast<uint8_t***>(lvl + 0x08);
    if (count <= 0 || arr == nullptr) return {};

    if (plat == arr[0] || lvl != s_mpPlanLevel || static_cast<int>(s_mpDepthPlan.size()) != count) {
        PrepareMovingPlatformDepthPlan(lvl);
    }

    int idx = -1;
    if (s_mpRenderCursor >= 0 && s_mpRenderCursor < count && arr[s_mpRenderCursor] == plat) {
        idx = s_mpRenderCursor;
        ++s_mpRenderCursor;
    } else {
        for (int i = 0; i < count; ++i) {
            if (arr[i] == plat) {
                idx = i;
                s_mpRenderCursor = i + 1;
                break;
            }
        }
    }
    if (idx < 0 || static_cast<size_t>(idx) >= s_mpDepthPlan.size()) return {};
    return s_mpDepthPlan[static_cast<size_t>(idx)];
}

static void __fastcall Hook_MovingPlatformRender(uint8_t* plat) {
    using OrigFn = void(__thiscall*)(void*);
    auto orig = reinterpret_cast<OrigFn>(0x483fd0);
    MotionBlurEntityScope mbScope(plat, true);
    if (plat == nullptr) {
        orig(plat);
        return;
    }

    IDirect3DDevice9* curDev = g_cachedDev;
    if (curDev != s_platEdgeCacheDev) {
        s_platEdgeSubMeshes.clear();
        s_platEdgeCacheDev = curDev;
        s_anyPlatEdgeVbModified = false;
    }

    const CustomThemeSettings eff = GetEffectiveTheme();
    uint8_t bodyStyle = eff.movingPlatforms;
    uint8_t borderStyle = eff.platformBorders;

    MovingPlatDepthPlan plan = ResolveMovingPlatformDepthPlan(plat);
    if (plan.skip) {
        if (borderStyle == 0u && s_anyPlatEdgeVbModified) {
            uint8_t* edgeModel = *reinterpret_cast<uint8_t**>(plat + 0x60);
            if (edgeModel != nullptr) {
                SyncMovingPlatEdgeUVs(edgeModel, false);
            }
        }
        return;
    }

    float bias = static_cast<float>(1u + plan.layer) * kPlatformDepthBiasStep;
    ScopedDepthBias depthGuard(GetD3DDevice(), bias);

    int32_t state = *reinterpret_cast<const int32_t*>(plat + 0x6c);
    ScopedWorldBoxPad platPad;
    BeginParkedMovingPlatPad(platPad, plat, state);

    if (bodyStyle == 0u && borderStyle == 0u && eff.terrain == 0u && eff.wallGradient == 0u) {
        if (s_anyPlatEdgeVbModified) {
            uint8_t* edgeModel = *reinterpret_cast<uint8_t**>(plat + 0x60);
            if (edgeModel != nullptr) {
                SyncMovingPlatEdgeUVs(edgeModel, false);
            }
        }
        orig(plat);
        return;
    }

    using DrawMeshFn   = void(__thiscall*)(void*, int);
    using SetUvMatFn   = void(__cdecl*)(void*, const float*);

    if (state >= 0 && state <= 1) {
        uint8_t* bodyModel = *reinterpret_cast<uint8_t**>(plat + state * 8 + 0x50);
        if (bodyModel != nullptr) {
            double yVal = static_cast<double>(*reinterpret_cast<const float*>(bodyModel + 0x34))
                        - *reinterpret_cast<const double*>(0x585020);
            int yInt = static_cast<int>(yVal);
            OnColorThemeChanged();
            g_wallDrawTarget = WALL_TARGET_MOVING_PLAT;
            Hook_SetHeightUV(bodyModel, yInt);
            reinterpret_cast<DrawMeshFn>(0x421460)(bodyModel, 0);
            g_wallDrawTarget = WALL_TARGET_TERRAIN;
            OnColorThemeChanged();
        }
    }

    uint8_t* edgeModel = *reinterpret_cast<uint8_t**>(plat + 0x60);
    if (state == 1 && edgeModel != nullptr) {
        int32_t animTick = *reinterpret_cast<const int32_t*>(plat + 0x68);
        if (borderStyle == 0u) {
            if (s_anyPlatEdgeVbModified) {
                SyncMovingPlatEdgeUVs(edgeModel, false);
            }
            int32_t visTick = animTick + static_cast<int32_t>(std::floor(GetPauseExtraTicks()));
            reinterpret_cast<void(__cdecl*)(void*, int32_t, int)>(0x495c50)(edgeModel, visTick, 0xd);
            reinterpret_cast<DrawMeshFn>(0x421460)(edgeModel, 0);
        } else {
            SyncMovingPlatEdgeUVs(edgeModel, true);

            float visTick = GetVisualEntityTick(GetWorldScreen(), animTick);
            float ticksPerColor = (borderStyle == 2u) ? 2.7f : 1.0f;
            float phase = std::fmod(visTick / (9.0f * ticksPerColor), 1.0f);
            if (phase < 0.0f) phase += 1.0f;

            float mat[16] = {
                1.0f, 0.0f, 0.0f, 0.0f,
                0.0f, 1.0f, 0.0f, 0.0f,
                phase, 0.0f, 1.0f, 0.0f,
                phase, 0.0f, 0.0f, 1.0f
            };
            reinterpret_cast<SetUvMatFn>(0x495a70)(edgeModel, mat);

            OnColorThemeChanged();
            g_inMovingPlatEdgeRender = true;
            reinterpret_cast<DrawMeshFn>(0x421460)(edgeModel, 0);
            g_inMovingPlatEdgeRender = false;
            OnColorThemeChanged();
        }
    }
}

static bool IsSwitchTexHash(uint32_t hash0) {
    return hash0 == 0x301C8879u || hash0 == 0xB2446CF3u;
}

struct CachedSwitchSubMesh {
    IDirect3DVertexBuffer9* vb = nullptr;
    uint32_t numVerts = 0;
    uint32_t stride = 0;
    uint32_t colorOff = 0;
    uint8_t appliedTheme = 0;
    bool hasSideVerts = false;
    std::vector<uint8_t> faceKind; // 0=top/other, 1=left (+Z), 2=right (+X)
    std::vector<uint32_t> origColors;
};

static IDirect3DDevice9* s_switchCacheDev = nullptr;
static bool s_anySwitchVbModified = false;
static std::vector<CachedSwitchSubMesh> s_switchSubMeshes;

static void SyncSwitchModelVertexColors(uint8_t* nodePtr, uint8_t targetTheme) {
    if (nodePtr == nullptr) return;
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
                        if (h1 == kTexturesFolderHash && IsSwitchTexHash(h0)) {
                            auto* vb = *reinterpret_cast<IDirect3DVertexBuffer9**>(sm + 0xa0);
                            uint32_t flags  = *reinterpret_cast<const uint32_t*>(sm + 0x80);
                            uint32_t stride = *reinterpret_cast<const uint32_t*>(sm + 0x84);
                            const uint8_t* p0 = *reinterpret_cast<const uint8_t* const*>(sm + 0x10);
                            const uint8_t* p1 = *reinterpret_cast<const uint8_t* const*>(sm + 0x14);
                            uint32_t numVerts = (p1 > p0) ? static_cast<uint32_t>((p1 - p0) / 12) : 0;
                            constexpr uint32_t colorOff = 24u;
                            if (vb != nullptr && numVerts > 0 && (flags & 3u) == 3u && stride >= 28u) {
                                CachedSwitchSubMesh* entry = nullptr;
                                for (auto& cached : s_switchSubMeshes) {
                                    if (cached.vb == vb && cached.numVerts == numVerts) {
                                        entry = &cached;
                                        break;
                                    }
                                }
                                if (entry == nullptr) {
                                    void* ptr = nullptr;
                                    if (SUCCEEDED(vb->Lock(0, 0, &ptr, D3DLOCK_READONLY)) && ptr != nullptr) {
                                        CachedSwitchSubMesh info;
                                        info.vb = vb;
                                        info.numVerts = numVerts;
                                        info.stride = stride;
                                        info.colorOff = colorOff;
                                        info.faceKind.resize(numVerts);
                                        info.origColors.resize(numVerts);
                                        uint8_t initialApplied = 0;
                                        const uint8_t* basePtr = static_cast<const uint8_t*>(ptr);
                                        for (uint32_t i = 0; i < numVerts; ++i) {
                                            const uint8_t* vptr = basePtr + i * stride;
                                            float nx = *reinterpret_cast<const float*>(vptr + 12u);
                                            float nz = *reinterpret_cast<const float*>(vptr + 20u);
                                            uint32_t col = *reinterpret_cast<const uint32_t*>(vptr + colorOff);
                                            uint8_t kind = 0;
                                            if (nz > 0.5f) {
                                                kind = 1;
                                            } else if (nx > 0.5f) {
                                                kind = 2;
                                            }
                                            info.faceKind[i] = kind;
                                            if (kind == 1 || kind == 2) {
                                                info.hasSideVerts = true;
                                            }
                                            if (kind == 1 && col == kAndroidSwitchLeftVCol) {
                                                info.origColors[i] = kPcSwitchLeftVCol;
                                                initialApplied = 1u;
                                            } else if (kind == 2 && col == kAndroidSwitchRightVCol) {
                                                info.origColors[i] = kPcSwitchRightVCol;
                                                initialApplied = 1u;
                                            } else if (kind == 1 && col == kJavaSwitchLeftVCol) {
                                                info.origColors[i] = kPcSwitchLeftVCol;
                                                initialApplied = 2u;
                                            } else if (kind == 2 && col == kJavaSwitchRightVCol) {
                                                info.origColors[i] = kPcSwitchRightVCol;
                                                initialApplied = 2u;
                                            } else {
                                                info.origColors[i] = col;
                                            }
                                        }
                                        vb->Unlock();
                                        info.appliedTheme = initialApplied;
                                        if (initialApplied != 0u) {
                                            s_anySwitchVbModified = true;
                                        }
                                        s_switchSubMeshes.push_back(std::move(info));
                                        entry = &s_switchSubMeshes.back();
                                    }
                                }
                                if (entry != nullptr && entry->hasSideVerts && entry->appliedTheme != targetTheme) {
                                    void* ptr = nullptr;
                                    if (SUCCEEDED(entry->vb->Lock(0, 0, &ptr, 0)) && ptr != nullptr) {
                                        uint8_t* basePtr = static_cast<uint8_t*>(ptr);
                                        for (uint32_t i = 0; i < entry->numVerts; ++i) {
                                            uint8_t kind = entry->faceKind[i];
                                            uint32_t outCol = entry->origColors[i];
                                            if (targetTheme == 1u) {
                                                if (kind == 1) outCol = kAndroidSwitchLeftVCol;
                                                else if (kind == 2) outCol = kAndroidSwitchRightVCol;
                                            } else if (targetTheme == 2u) {
                                                if (kind == 1) outCol = kJavaSwitchLeftVCol;
                                                else if (kind == 2) outCol = kJavaSwitchRightVCol;
                                            }
                                            *reinterpret_cast<uint32_t*>(basePtr + i * entry->stride + entry->colorOff) = outCol;
                                        }
                                        entry->vb->Unlock();
                                        entry->appliedTheme = targetTheme;
                                        if (targetTheme != 0u) {
                                            s_anySwitchVbModified = true;
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
                sm += 0xa8;
            }
        }
        SyncSwitchModelVertexColors(node + 0xec, targetTheme);
        node = *reinterpret_cast<uint8_t**>(node + 0xf4);
    }
}

static void __fastcall Hook_SwitchRender(uint8_t* sw) {
    using OrigFn = void(__thiscall*)(void*);
    auto orig = reinterpret_cast<OrigFn>(0x485c30);
    MotionBlurEntityScope mbScope(sw, true);
    if (sw == nullptr) {
        orig(sw);
        return;
    }

    IDirect3DDevice9* curDev = g_cachedDev;
    if (curDev != s_switchCacheDev) {
        s_switchSubMeshes.clear();
        s_switchCacheDev = curDev;
        s_anySwitchVbModified = false;
    }

    uint8_t targetTheme = GetEffectiveTheme().switches;
    if (targetTheme == 0u && !s_anySwitchVbModified) {
        orig(sw);
        return;
    }

    uint8_t* model = *reinterpret_cast<uint8_t**>(sw + 0x30);
    if (model != nullptr) {
        SyncSwitchModelVertexColors(model, targetTheme);
    }
    orig(sw);
}

struct SavedHoloTexMatAnim {
    uint8_t* entry;
    void*    savedAnim;
};

static void ApplyHoloSwitchSmoothUV(
    uint8_t* nodePtr, float phase,
    SavedHoloTexMatAnim* saved, int& savedCount, int maxSaved
) {
    if (nodePtr == nullptr) return;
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
                        if (h1 == kTexturesFolderHash && h0 == kRainbowCubeHash) {
                            uint8_t* tm = *reinterpret_cast<uint8_t**>(mat + 0x2c);
                            uint8_t* tmEnd = *reinterpret_cast<uint8_t**>(mat + 0x30);
                            while (tm != nullptr && tm < tmEnd) {
                                if (savedCount < maxSaved) {
                                    saved[savedCount++] = {
                                        tm,
                                        *reinterpret_cast<void**>(tm + 0x40)
                                    };
                                }
                                *reinterpret_cast<void**>(tm + 0x40) = nullptr;
                                float uvMat[16] = {
                                    1.0f, 0.0f, 0.0f, 0.0f,
                                    0.0f, 1.0f, 0.0f, 0.0f,
                                    phase, 0.0f, 1.0f, 0.0f,
                                    phase, 0.0f, 0.0f, 1.0f
                                };
                                std::memcpy(tm, uvMat, sizeof(uvMat));
                                tm += 0x48;
                            }
                        }
                    }
                }
                sm += 0xa8;
            }
        }
        ApplyHoloSwitchSmoothUV(node + 0xec, phase, saved, savedCount, maxSaved);
        node = *reinterpret_cast<uint8_t**>(node + 0xf4);
    }
}

static void __fastcall Hook_HoloSwitchRender(uint8_t* holo) {
    using OrigFn = void(__thiscall*)(void*);
    auto orig = reinterpret_cast<OrigFn>(0x486150);
    MotionBlurEntityScope mbScope(holo, false);
    if (holo == nullptr) {
        orig(holo);
        return;
    }

    uint8_t holoStyle = GetEffectiveTheme().hintTile;
    uint8_t* ws = *reinterpret_cast<uint8_t**>(0x5f9064);
    float smoothFrame = (ws != nullptr) ? GetVisualWsFrame(ws) : 0.0f;
    float phase = 0.0f;
    if (holoStyle == 0u) {
        // PC: 13 pastel colors over 65 ticks (5 ticks/color, matching holoswitch.ema)
        phase = std::fmod(smoothFrame / 65.0f, 1.0f);
        if (phase < 0.0f) phase += 1.0f;
    } else if (holoStyle == 1u) {
        // Android: max(0, ((tick / 2) % (8 + 2)) - 2) @ 30 Hz (20 ticks total: 4-tick #78a8e8 hold + 16-tick 8-color sweep)
        float step = std::fmod(smoothFrame / 2.0f, 10.0f);
        if (step < 0.0f) step += 10.0f;
        phase = (step > 2.0f) ? ((step - 2.0f) / 8.0f) : 0.0f;
    } else {
        // Java: max(0, ((as / 2) % (4 + 2)) - 2) @ 22 Hz (12 Java ticks = 16.36 PC ticks: 2-step #78a8e8 hold + 4-step 4-color sweep)
        constexpr float kJavaStepTicks = 2.0f * 30.0f / 22.0f;
        float step = std::fmod(smoothFrame / kJavaStepTicks, 6.0f);
        if (step < 0.0f) step += 6.0f;
        phase = (step > 2.0f) ? ((step - 2.0f) / 4.0f) : 0.0f;
    }
    // Compensate for holoswitch.rmdl vertex U midpoint (~0.0342) so phase=0 samples exact color[0]
    constexpr float kHoloSwitchBaseU = 0.0342f;
    phase = std::fmod(phase - kHoloSwitchBaseU, 1.0f);
    if (phase < 0.0f) phase += 1.0f;

    SavedHoloTexMatAnim saved[16]{};
    int savedCount = 0;
    uint8_t* model = *reinterpret_cast<uint8_t**>(holo + 0x28);
    if (model != nullptr) {
        ApplyHoloSwitchSmoothUV(model, phase, saved, savedCount, 16);
    }

    OnColorThemeChanged();
    g_inHoloSwitchRender = true;
    orig(holo);
    g_inHoloSwitchRender = false;
    OnColorThemeChanged();

    for (int i = 0; i < savedCount; ++i) {
        *reinterpret_cast<void**>(saved[i].entry + 0x40) = saved[i].savedAnim;
    }
}

static void EmitTopQuad(
    BumperFlashVert* out, float x0, float x1, float z0, float z1, float y, D3DCOLOR col
) {
    out[0] = {x0, y, z0, col};
    out[1] = {x1, y, z0, col};
    out[2] = {x1, y, z1, col};
    out[3] = {x0, y, z0, col};
    out[4] = {x1, y, z1, col};
    out[5] = {x0, y, z1, col};
}

static int EmitTopRing(
    BumperFlashVert* out, float cx, float cz, float y, float halfOuter, float halfInner, D3DCOLOR col
) {
    if (halfInner <= 0.001f) {
        EmitTopQuad(out, cx - halfOuter, cx + halfOuter, cz - halfOuter, cz + halfOuter, y, col);
        return 6;
    }
    const float ox[4] = {cx - halfOuter, cx + halfOuter, cx + halfOuter, cx - halfOuter};
    const float oz[4] = {cz - halfOuter, cz - halfOuter, cz + halfOuter, cz + halfOuter};
    const float ix[4] = {cx - halfInner, cx + halfInner, cx + halfInner, cx - halfInner};
    const float iz[4] = {cz - halfInner, cz - halfInner, cz + halfInner, cz + halfInner};
    for (int k = 0; k < 4; ++k) {
        int kn = (k + 1) & 3;
        BumperFlashVert* dst = out + k * 6;
        dst[0] = {ox[k],  y, oz[k],  col};
        dst[1] = {ox[kn], y, oz[kn], col};
        dst[2] = {ix[kn], y, iz[kn], col};
        dst[3] = {ox[k],  y, oz[k],  col};
        dst[4] = {ix[kn], y, iz[kn], col};
        dst[5] = {ix[k],  y, iz[k],  col};
    }
    return 24;
}

static void RenderMobileShrinker(
    IDirect3DDevice9* dev, const uint8_t* shrinker, const uint8_t* lvl, const uint8_t* ws
) {
    float cx   = static_cast<float>(*reinterpret_cast<const int32_t*>(shrinker + 0x04)) + 15.0f;
    float cz   = static_cast<float>(*reinterpret_cast<const int32_t*>(shrinker + 0x08)) + 15.0f;
    float topY = static_cast<float>(*reinterpret_cast<const int32_t*>(shrinker + 0x0c)) + 0.03f;
    bool isToBig = (*reinterpret_cast<const int32_t*>(shrinker + 0x14) != 0);

    float smoothFrame = (ws != nullptr) ? GetVisualWsFrame(ws) : 0.0f;
    float u = std::fmod(smoothFrame, 50.0f) / 50.0f;
    if (u < 0.0f) u += 1.0f;
    float raw = isToBig ? u : (1.0f - u);
    float s1 = (std::max)(raw * 1.1f, 0.3f);

    float alpha = 1.0f;
    float scale = s1;
    if (s1 > 1.0f) {
        alpha = std::clamp((1.1f - s1) / 0.1f, 0.0f, 1.0f);
        scale = 1.0f;
    } else if (s1 < 0.4f) {
        alpha = std::clamp((s1 - 0.3f) / 0.1f, 0.0f, 1.0f);
    }
    int alphaByte = std::clamp(static_cast<int>(std::lround(alpha * 255.0f)), 0, 255);
    if (alphaByte <= 0) return;

    uint8_t themeIdx = (lvl != nullptr) ? (lvl[0x6c] & 3u) : 0u;
    float cPhase = std::fmod(smoothFrame, 9.0f);
    if (cPhase < 0.0f) cPhase += 9.0f;
    int i0 = static_cast<int>(cPhase) % 9;
    int i1 = (i0 + 1) % 9;
    float frac = cPhase - std::floor(cPhase);
    Rgb8 rgb = LerpRgb8(kAndroidPlatEdgePalette[themeIdx][i0][1], kAndroidPlatEdgePalette[themeIdx][i1][1], frac);
    D3DCOLOR col = PackArgb(static_cast<uint8_t>(alphaByte), rgb);

    float halfOuter = scale * 15.0f + 0.002f;
    float thick = scale * 4.0f + 1.0f;
    float halfInner = (std::max)(0.0f, halfOuter - thick);

    BumperFlashVert verts[24];
    int vertCount = EmitTopRing(verts, cx, cz, topY, halfOuter, halfInner, col);
    ScopedBumperFlashD3DState guard(dev);
    dev->DrawPrimitiveUP(D3DPT_TRIANGLELIST, static_cast<UINT>(vertCount / 3), verts, sizeof(BumperFlashVert));
}

static void RenderJavaShrinker(IDirect3DDevice9* dev, const uint8_t* shrinker, const uint8_t* ws) {
    float cx   = static_cast<float>(*reinterpret_cast<const int32_t*>(shrinker + 0x04)) + 15.0f;
    float cz   = static_cast<float>(*reinterpret_cast<const int32_t*>(shrinker + 0x08)) + 15.0f;
    float topY = static_cast<float>(*reinterpret_cast<const int32_t*>(shrinker + 0x0c)) + 0.03f;
    bool isToBig = (*reinterpret_cast<const int32_t*>(shrinker + 0x14) != 0);

    constexpr float kJavaFullHalf = 15.002f;
    constexpr float kJavaCoreHalf = kJavaFullHalf * (14.0f / 50.0f);
    static const Rgb8 kJavaShrinkerDark = {0x00, 0x1d, 0x54};
    static const Rgb8 kJavaShrinkerMid  = {0x37, 0x62, 0x8b};
    static const Rgb8 kJavaFlashOuter[4] = {
        {0x88, 0xaf, 0xbf}, {0x6d, 0x98, 0xaf}, {0x52, 0x81, 0x9f}, {0x1c, 0x42, 0x76}
    };
    static const Rgb8 kJavaFlashInner[4] = {
        {0x37, 0x62, 0x8b}, {0x29, 0x52, 0x80}, {0x1c, 0x42, 0x76}, {0x00, 0x22, 0x61}
    };
    static const float kJavaShrinkScales[5] = {
        42.0f / 50.0f, 36.0f / 50.0f, 30.0f / 50.0f, 22.0f / 50.0f, 14.0f / 50.0f
    };

    float smoothFrame = (ws != nullptr) ? GetVisualWsFrame(ws) : 0.0f;
    float t = std::fmod(smoothFrame * (22.0f / 30.0f), 22.0f);
    if (t < 0.0f) t += 22.0f;
    float tEff = isToBig ? (22.0f - t) : t;
    if (tEff >= 22.0f) tEff -= 22.0f;

    BumperFlashVert verts[30];
    int vertCount = 0;
    if (tEff < 4.0f) {
        EmitTopQuad(
            verts, cx - kJavaFullHalf, cx + kJavaFullHalf, cz - kJavaFullHalf, cz + kJavaFullHalf,
            topY, PackArgb(0xffu, kJavaShrinkerDark)
        );
        vertCount = 6;
    } else if (tEff < 14.0f) {
        float pos = ((tEff - 4.0f) / 10.0f) * 4.0f;
        int idx = std::clamp(static_cast<int>(pos), 0, 3);
        float frac = std::clamp(pos - static_cast<float>(idx), 0.0f, 1.0f);
        float sc = kJavaShrinkScales[idx] + (kJavaShrinkScales[idx + 1] - kJavaShrinkScales[idx]) * frac;
        float h = sc * kJavaFullHalf;
        EmitTopQuad(verts, cx - h, cx + h, cz - h, cz + h, topY, PackArgb(0xffu, kJavaShrinkerMid));
        vertCount = 6;
    } else {
        float pos = ((tEff - 14.0f) / 8.0f) * 3.0f;
        int idx = std::clamp(static_cast<int>(pos), 0, 2);
        float frac = std::clamp(pos - static_cast<float>(idx), 0.0f, 1.0f);
        D3DCOLOR cOuter = PackArgb(0xffu, LerpRgb8(kJavaFlashOuter[idx], kJavaFlashOuter[idx + 1], frac));
        D3DCOLOR cInner = PackArgb(0xffu, LerpRgb8(kJavaFlashInner[idx], kJavaFlashInner[idx + 1], frac));
        vertCount = EmitTopRing(verts, cx, cz, topY, kJavaFullHalf, kJavaCoreHalf, cOuter);
        EmitTopQuad(
            verts + vertCount, cx - kJavaCoreHalf, cx + kJavaCoreHalf, cz - kJavaCoreHalf, cz + kJavaCoreHalf,
            topY, cInner
        );
        vertCount += 6;
    }

    ScopedBumperFlashD3DState guard(dev);
    dev->DrawPrimitiveUP(D3DPT_TRIANGLELIST, static_cast<UINT>(vertCount / 3), verts, sizeof(BumperFlashVert));
}

static void SyncShrinkerNodeTimer(const uint8_t* shrinker) {
    if (shrinker == nullptr) return;
    uint8_t* model = *reinterpret_cast<uint8_t* const*>(shrinker + 0x18);
    if (model == nullptr) return;
    uint8_t* rootNode = *reinterpret_cast<uint8_t* const*>(model + 0x00);
    if (rootNode == nullptr) return;
    rootNode[0x1ad] = 0; // clear Node::updateTimer updated-this-frame guard (0x42539d / 0x425721)
    uint8_t* nodeTimer = *reinterpret_cast<uint8_t* const*>(rootNode + 0xdc);
    if (nodeTimer != nullptr) {
        *reinterpret_cast<float*>(nodeTimer + 0x10) = *reinterpret_cast<const float*>(model + 0x20);
    }
}

static void __fastcall Hook_ShrinkerRender(uint8_t* shrinker) {
    using OrigFn = void(__thiscall*)(void*);
    auto orig = reinterpret_cast<OrigFn>(0x486f50);
    MotionBlurEntityScope mbScope(shrinker, false);
    if (shrinker != nullptr) {
        SyncShrinkerNodeTimer(shrinker);
    }
    uint8_t shrinkerStyle = GetEffectiveTheme().shrinkers;
    if (shrinkerStyle == 0u || shrinker == nullptr) {
        orig(shrinker);
        return;
    }
    if (shrinker[0x10] == 0) return;

    const uint8_t* model = *reinterpret_cast<const uint8_t* const*>(shrinker + 0x18);
    if (model != nullptr && ((*reinterpret_cast<const uint32_t*>(model + 0x2c) & 0x800u) != 0u)) {
        return;
    }

    IDirect3DDevice9* dev = GetD3DDevice();
    if (dev == nullptr) {
        orig(shrinker);
        return;
    }

    uint8_t* ws = GetWorldScreen();
    if (shrinkerStyle == 1u) {
        RenderMobileShrinker(dev, shrinker, GetLevel(), ws);
    } else {
        RenderJavaShrinker(dev, shrinker, ws);
    }
}

static void __fastcall Hook_FallingPlatformRender(uint8_t* plat) {
    using OrigFn = void(__thiscall*)(void*);
    auto orig = reinterpret_cast<OrigFn>(0x486b20);
    MotionBlurEntityScope mbScope(plat, true);
    if (plat == nullptr) {
        orig(plat);
        return;
    }

    ScopedDepthBias depthGuard(GetD3DDevice(), kFallingPlatformDepthBias);
    if (GetEffectiveTheme().fallingPlatforms != 1u) {
        orig(plat);
        return;
    }

    int hTiles = GetLevelHeightTiles();
    float H = (static_cast<float>(hTiles) - 0.5f) * 30.0f;
    if (H < 30.0f) H = 30.0f;
    int32_t y = *reinterpret_cast<const int32_t*>(plat + 0x0c);
    float t = std::clamp(1.0f - (static_cast<float>(y) + 13.0f) / H, 0.0f, 1.0f);
    int bucket = std::clamp(static_cast<int>(std::lround(t * 15.0f)), 0, 15);

    OnColorThemeChanged();
    g_mobileFallingBucket = bucket;
    orig(plat);
    g_mobileFallingBucket = -1;
    OnColorThemeChanged();
}

static void __fastcall Hook_SetMeshLightingState(
    void* renderer, void*, uint32_t enableLighting, uint32_t useVertexColor
) {
    if (g_prismMatOverride) {
        useVertexColor = 0; // D3DMCS_MATERIAL so D3DMATERIAL9::Diffuse drives lighting instead of D3DFVF_DIFFUSE
    }
    reinterpret_cast<void(__thiscall*)(void*, uint32_t, uint32_t)>(0x405c20)(
        renderer, enableLighting, useVertexColor
    );
}

static void __declspec(naked) Hook_LitMeshColorOp() {
    // Replaces `push 5; push 1; push 0; push eax; call edx` at 0x406565..0x40656d (9B -> call + 4x nop).
    // Preserves ebx, esi, edi, ebp.
    __asm {
        cmp byte ptr [g_prismMatOverride], 0
        jne use_select_arg2
        push 5 // D3DTOP_MODULATE2X
        jmp do_call
    use_select_arg2:
        push 3 // D3DTOP_SELECTARG2
    do_call:
        push 1 // D3DTSS_COLOROP
        push 0 // stage 0
        push eax
        call edx
        ret
    }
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

static void __fastcall Hook_DarkCubeRender(void* cube) {
    using OrigFn = void(__thiscall*)(void*);
    MotionBlurEntityScope mbScope(cube, true, true);
    const CustomThemeSettings eff = GetEffectiveTheme();
    ScopedThemeLight darkLight;
    BeginDarkCubeLight(darkLight, eff, true);
    reinterpret_cast<OrigFn>(0x48c630)(cube);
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
    reinterpret_cast<OrigFn>(0x407410)(renderer);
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

void __cdecl ResetColorThemeLevelCaches() {
    ReleaseWallSubMeshBuffers();

    g_bumperAnimStates.clear();
    g_bumperFlashLevel = nullptr;
    g_bumperFlashLastWsFrame = 0;

    s_platEdgeSubMeshes.clear();
    s_anyPlatEdgeVbModified = false;

    s_switchSubMeshes.clear();
    s_anySwitchVbModified = false;

    s_mpDepthPlan.clear();
    s_mpEntries.clear();
    s_mpOrder.clear();
    s_mpKept.clear();
    s_mpPlanLevel = nullptr;
    s_mpRenderCursor = 0;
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

void RegisterColorTheme() {
    // 1. Texture::apply D3D texture lookup (0x40d02a..0x40d031, 8B)
    static const uint8_t exTexApply[8] = {0xe8, 0x91, 0x16, 0x00, 0x00, 0x8b, 0x4e, 0x2c};
    RegRelCall(0x40d02a, exTexApply, 8, 8, &Hook_TextureApplyLoadTex, 0x90);

    // 2. WorldScreen::render Light::apply (0x47b245, 5B)
    static const uint8_t exLightApply[5] = {0xe8, 0xc6, 0xe5, 0x06, 0x00};
    RegRelCall(0x47b245, exLightApply, 5, 5, &Hook_LightApply);

    // 3. WorldScreen::render Bumper::render (0x47b269, 5B)
    static const uint8_t exBumperRender[5] = {0xe8, 0x32, 0x9d, 0x00, 0x00};
    RegRelCall(0x47b269, exBumperRender, 5, 5, &Hook_BumperRender);

    // 4. Cube::update Cube::computeMaterialColor (0x490c82, 5B)
    static const uint8_t exCubeMat[5] = {0xe8, 0xa9, 0x01, 0x00, 0x00};
    RegRelCall(0x490c82, exCubeMat, 5, 5, &Hook_ComputeCubeMatColor_Naked);

    // 5. WorldScreen::render static level Model::render (0x47b220, 5B)
    static const uint8_t exStaticLvl[5] = {0xe8, 0x3b, 0x62, 0xfa, 0xff};
    RegRelCall(0x47b220, exStaticLvl, 5, 5, &Hook_StaticLevelRender);

    // 6. SetHeightUV (0x495bb0..0x495bb5, 6B -> jmp)
    static const uint8_t exSetHeightUv[6] = {0x55, 0x8b, 0xec, 0x83, 0xec, 0x40};
    RegRelJmp(0x495bb0, exSetHeightUv, 6, 6, &Hook_SetHeightUV, 0x90);

    // 7. Material::apply D3DTSS_COLOROP (0x4372d9..0x4372df, 7B -> call + nop)
    static const uint8_t exMatColorOp[7] = {0x8b, 0x56, 0x1c, 0x8b, 0x54, 0xfa, 0x08};
    RegRelCall(0x4372d9, exMatColorOp, 7, 7, &Hook_MaterialColorOp, 0x90);

    // 8. WorldScreen::render Prism::render (0x47b3b9, 5B)
    static const uint8_t exPrismRender[5] = {0xe8, 0x42, 0xc4, 0x00, 0x00};
    RegRelCall(0x47b3b9, exPrismRender, 5, 5, &Hook_PrismRender);

    // 9. WorldScreen::render post-prism Renderer::renderTransparents (0x47b3d5, 5B)
    static const uint8_t exPrismTransparents[5] = {0xe8, 0x36, 0xc0, 0xf8, 0xff};
    RegRelCall(0x47b3d5, exPrismTransparents, 5, 5, &Hook_PrismRenderTransparents);

    // 10. Material::apply D3DMATERIAL9 load (0x437289..0x437292, 10B -> call + nop)
    static const uint8_t exMatLoadD3DMat[10] = {0xe8, 0x32, 0x74, 0xfd, 0xff, 0x8b, 0x08, 0x8d, 0x56, 0x60};
    RegRelCall(0x437289, exMatLoadD3DMat, 10, 10, &Hook_MaterialLoadD3DMat, 0x90);

    // 11. Cube::ComputePalette palette table select (0x48b98c..0x48b99e, 19B -> call + nop)
    static const uint8_t exSelectCubePal[19] = {
        0xc7, 0x45, 0xf0, 0x84, 0x9b, 0x58, 0x00,
        0x83, 0xfb, 0x03, 0x74, 0x07,
        0xc7, 0x45, 0xf0, 0x50, 0x9b, 0x58, 0x00
    };
    RegRelCall(0x48b98c, exSelectCubePal, 19, 19, &Hook_SelectCubePaletteTable, 0x90);

    // 12. Cube::update Cube::ComputePalette call (0x490ccf, 5B)
    static const uint8_t exComputeCubePal[5] = {0xe8, 0xac, 0xac, 0xff, 0xff};
    RegRelCall(0x490ccf, exComputeCubePal, 5, 5, &Hook_ComputeCubePalette);

    // 13. WorldScreen::render MovingPlatform::render (0x47b2aa, 5B)
    static const uint8_t exMovingPlatRender[5] = {0xe8, 0x21, 0x8d, 0x00, 0x00};
    RegRelCall(0x47b2aa, exMovingPlatRender, 5, 5, &Hook_MovingPlatformRender);

    // 14. Renderer::setVertexFormat lighting/color-vertex call (0x40654f, 5B)
    static const uint8_t exSetMeshLightState[5] = {0xe8, 0xcc, 0xf6, 0xff, 0xff};
    RegRelCall(0x40654f, exSetMeshLightState, 5, 5, &Hook_SetMeshLightingState);

    // 15. Renderer::setVertexFormat lit D3DTSS_COLOROP (0x406565..0x40656d, 9B -> call + nop)
    static const uint8_t exLitMeshColorOp[9] = {0x6a, 0x05, 0x6a, 0x01, 0x6a, 0x00, 0x50, 0xff, 0xd2};
    RegRelCall(0x406565, exLitMeshColorOp, 9, 9, &Hook_LitMeshColorOp, 0x90);

    // 16. Cube::update Diffuse computeMaterialColor (0x490bd5, 5B)
    static const uint8_t exCubeDiff[5] = {0xe8, 0x56, 0x02, 0x00, 0x00};
    RegRelCall(0x490bd5, exCubeDiff, 5, 5, &Hook_ComputeCubeDiffuse_Naked);

    // 17. WorldScreen::render Ghost Cube::render Transparents (0x47b406, 5B)
    static const uint8_t exGhostCubeTransp[5] = {0xe8, 0x05, 0xc0, 0xf8, 0xff};
    RegRelCall(0x47b406, exGhostCubeTransp, 5, 5, &Hook_GhostCubeTransparents);

    // 18. WorldScreen::render Switch::render (0x47b309, 5B)
    static const uint8_t exSwitchRender[5] = {0xe8, 0x22, 0xa9, 0x00, 0x00};
    RegRelCall(0x47b309, exSwitchRender, 5, 5, &Hook_SwitchRender);

    // 19. WorldScreen::render HoloSwitch::render (0x47b330, 5B)
    static const uint8_t exHoloSwitchRender[5] = {0xe8, 0x1b, 0xae, 0x00, 0x00};
    RegRelCall(0x47b330, exHoloSwitchRender, 5, 5, &Hook_HoloSwitchRender);

    // 20. WorldScreen::render Shrinker::render (0x47b359, 5B)
    static const uint8_t exShrinkerRender[5] = {0xe8, 0xf2, 0xbb, 0x00, 0x00};
    RegRelCall(0x47b359, exShrinkerRender, 5, 5, &Hook_ShrinkerRender);

    // 21. WorldScreen::render FallingPlatform::render (0x47b2da, 5B)
    static const uint8_t exFallingPlatRender[5] = {0xe8, 0x41, 0xb8, 0x00, 0x00};
    RegRelCall(0x47b2da, exFallingPlatRender, 5, 5, &Hook_FallingPlatformRender);

    // 22. WorldScreen::render DarkCube Cube::render (0x47b3f8, 5B)
    static const uint8_t exDarkCubeRender[5] = {0xe8, 0x33, 0x12, 0x01, 0x00};
    RegRelCall(0x47b3f8, exDarkCubeRender, 5, 5, &Hook_DarkCubeRender);

    // 23. WorldScreen::render HintGhost Cube::renderGhost (0x47b3ff, 5B)
    static const uint8_t exHintGhostRender[5] = {0xe8, 0x6c, 0x12, 0x01, 0x00};
    RegRelCall(0x47b3ff, exHintGhostRender, 5, 5, &Hook_HintGhostRender);

    // 24. WorldScreen::start Cube::resetToGrid (0x47f969, 5B)
    static const uint8_t exStartResetCube[5] = {0xe8, 0xc2, 0xe2, 0x00, 0x00};
    RegRelCall(0x47f969, exStartResetCube, 5, 5, &Hook_StartLevelResetPlayerCube);
}
