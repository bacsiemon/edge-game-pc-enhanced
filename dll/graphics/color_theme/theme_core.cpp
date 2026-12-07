#include "graphics/color_theme/theme_shared.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <vector>

namespace edgemod {

uint8_t             g_colorTheme        = 0;
CustomThemeSettings g_customTheme       = {};
uint8_t             g_customThemeInited = 0;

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
        s.overlapEffect    = 1;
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
        s.overlapEffect    = 2;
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
    s.overlapEffect    = clamp3(s.overlapEffect);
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


// [0]=top odd, [1]=top even, [2]=left top, [3]=left bottom, [4]=right top, [5]=right bottom,
// [6]=planet top, [7]=planet left top, [8]=planet left bottom, [9]=planet right top, [10]=planet right bottom
const Rgb8 kAndroidLevelPalette[4][11] = {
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
const Rgb8 kAndroidPlatEdgePalette[4][9][3] = {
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
const Rgb8 kJavaBumperSprPal[4][18] = {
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

IDirect3DDevice9*  g_cachedDev = nullptr;
static IDirect3DTexture9* g_themeTex[2][kTargetTexCount] = {};
static IDirect3DTexture9* g_javaMovingPlatTex[4] = {};
static IDirect3DTexture9* g_javaBumperTex[4] = {};
static IDirect3DTexture9* g_platEdgeTex[2][4] = {};
static IDirect3DTexture9* g_holoSwitchTex[3] = {};
static IDirect3DTexture9* g_mobileJavaStarTex[2] = {};
static IDirect3DTexture9* g_mobileFallingTex[4][16] = {};
static void*              g_pcLevelWallSp[4][2] = {};
static void*              g_pcPlanetSp[4][2] = {};
bool               g_inSkyboxStarRender = false;


int            g_mobileFallingBucket    = -1;
WallDrawTarget g_wallDrawTarget         = WALL_TARGET_TERRAIN;
bool           g_inMovingPlatEdgeRender = false;
bool           g_inHoloSwitchRender     = false;



static inline uint8_t ScaleByte(uint8_t v, float s) {
    int iv = static_cast<int>(std::lround(static_cast<float>(v) * s));
    return static_cast<uint8_t>(std::clamp(iv, 0, 255));
}

static inline Rgb8 ScaleRgb(Rgb8 c, float s) {
    return {ScaleByte(c.r, s), ScaleByte(c.g, s), ScaleByte(c.b, s)};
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



void ReleaseCachedTexturesOnDeviceChange(IDirect3DDevice9* d3dDev) {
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

    // Fast path for vanilla PC theme outside holo-switch / moving-platform-edge / preview renders.
    if (g_colorTheme == 0u && !g_inHoloSwitchRender && !g_inMovingPlatEdgeRender && !IsGraphicsPreviewActive()) {
        return defaultTex;
    }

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

IDirect3DTexture9* GetPreviewPlanetD3DTex(IDirect3DDevice9* dev, uint8_t themeIdx, uint8_t planetStyle) {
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

void ScopedThemeLight::BeginRestorePc() {
    dev = GetThemeD3DDevice();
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

void ScopedThemeLight::BeginSingle(D3DCOLORVALUE diffuse, D3DVECTOR dir) {
    dev = GetThemeD3DDevice();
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

void ScopedThemeLight::BeginWorldStyle(uint8_t style) {
    if (style == 0u) {
        if (GetEffectiveTheme().playerCube != 0u) {
            BeginRestorePc();
        }
        return;
    }
    dev = GetThemeD3DDevice();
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

ScopedThemeLight::~ScopedThemeLight() {
    if (dev == nullptr) return;
    if (hasSaved0) dev->SetLight(0, &saved0);
    if (hasSaved1) {
        if (hasSaved0 && g_hasPcLight1 && saved1En) {
            dev->SetLight(1, &saved1);
        }
        dev->LightEnable(1, saved1En);
    }
}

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


bool         g_prismMatOverride       = false;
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

int g_javaCubeDeltaTopRight[3] = {55, 55, 55};
uint32_t g_rawCubePal15 = 0xffffffu;

void __cdecl Hook_ComputeCubePalette(int theme) {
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

void __cdecl ResetColorThemeLevelCaches() {
    ReleaseWallSubMeshBuffers();
    ResetThemeEntityCaches();
}

} // namespace edgemod

void RegisterColorThemeCore() {
    using namespace edgemod;

    // 1. Texture::apply D3D texture lookup (0x40d02a..0x40d031, 8B)
    static const uint8_t exTexApply[8] = {0xe8, 0x91, 0x16, 0x00, 0x00, 0x8b, 0x4e, 0x2c};
    RegRelCall(0x40d02a, exTexApply, 8, 8, &Hook_TextureApplyLoadTex, 0x90);

    // 2. WorldScreen::render Light::apply (0x47b245, 5B)
    static const uint8_t exLightApply[5] = {0xe8, 0xc6, 0xe5, 0x06, 0x00};
    RegRelCall(0x47b245, exLightApply, 5, 5, &Hook_LightApply);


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


    // 14. Renderer::setVertexFormat lighting/color-vertex call (0x40654f, 5B)
    static const uint8_t exSetMeshLightState[5] = {0xe8, 0xcc, 0xf6, 0xff, 0xff};
    RegRelCall(0x40654f, exSetMeshLightState, 5, 5, &Hook_SetMeshLightingState);

    // 15. Renderer::setVertexFormat lit D3DTSS_COLOROP (0x406565..0x40656d, 9B -> call + nop)
    static const uint8_t exLitMeshColorOp[9] = {0x6a, 0x05, 0x6a, 0x01, 0x6a, 0x00, 0x50, 0xff, 0xd2};
    RegRelCall(0x406565, exLitMeshColorOp, 9, 9, &Hook_LitMeshColorOp, 0x90);

}
