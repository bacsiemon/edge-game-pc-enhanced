#pragma once

#include "config/settings.h"
#include <windows.h>

namespace edgemod {

// UI Scale & Render Target (graphics/ui_scale_rt.cpp)
bool  __cdecl ClampUiScale(float* inOutVal);
float __cdecl GetEffectiveUiScale();
void  __cdecl ApplyUiScale(void* screenMgr);
void  __cdecl VirtualRectToUiScissorLtrb(
    const uint8_t* renderer, int32_t x, int32_t y, int32_t w, int32_t h,
    int32_t* outLtrb, int32_t* outDrawW, int32_t* outDrawH
);
EdgeWString* __cdecl FmtFloatWstr(double val, EdgeWString* out);

// Display Mode (graphics/display_mode.cpp)
uint8_t __cdecl GetDisplayMode();
void    __cdecl ApplyDisplayMode(uint8_t mode, bool saveSettings);
bool    __cdecl HandleDisplayModeWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam, LRESULT* outResult);

// Cube overlap visual effect & cube stencil shadows (graphics/color_theme/theme_cubes.cpp)
struct OverlapQpcClock {
    LARGE_INTEGER freq{};
    LARGE_INTEGER last{};
    bool          init = false;
};

float __cdecl StepOverlapQpcDt(OverlapQpcClock* clk, bool allowAdvance);
bool  __cdecl ExtractCubeWorldPose(
    const uint8_t* cube, float outCenter[3], float outRot[3][3], float* outHalf
);
float __cdecl ComputePcOverlapAlpha(const float posA[3], const float posB[3]);
float __cdecl ComputeMobileOverlapFactor(
    const float otherPos[3], float otherHalf,
    const float playerPos[3], float playerHalf
);
void  __cdecl RenderMobileOverlapCube(
    void* d3dDev,
    const float center[3], const float rot[3][3], float half,
    float dissolveFactor,
    bool useDarkCubeThemeShading,
    float baseR, float baseG, float baseB
);
void  __cdecl RenderCubeStencilShadowVolume(
    void* d3dDev,
    const float center[3], const float rot[3][3], float half,
    float alphaScale
);
void  __cdecl ResetDarkCubeOverlapState();

// Color Theme & Custom Shatter (graphics/color_theme/)
CustomThemeSettings MakePresetThemeSettings(uint8_t preset);
CustomThemeSettings ClampCustomThemeSettings(CustomThemeSettings s);
CustomThemeSettings GetEffectiveTheme();
void SyncEffectiveThemeGlobals();
void __cdecl RenderThemedSkybox(const uint8_t* renderer, void (__cdecl* origRender)(const uint8_t*));
void OnColorThemeChanged();
void __cdecl ResetColorThemeLevelCaches();
uint32_t __cdecl GetCleanHintGhostBaseRgb();
uint32_t __fastcall RenderPlayerCubeWithColorTheme(void* cube);
void __cdecl TriggerMobileCubeShatter(float cx, float cy, float cz, bool isPreview);
void __cdecl ResetCustomShatterEffectState();
void __cdecl RenderCustomShatterEffect_Impl();

// Hint Ghost (graphics/hint_ghost.cpp)
void __cdecl BeginCustomHintGhostOverride(const uint8_t* ws, uint8_t style);
void __cdecl EndCustomHintGhostOverride();
bool __cdecl IsCustomHintGhostOverrideActive();
bool __cdecl TryDrawCustomHintGhostSubMesh(void* d3dDev, const uint8_t* subMesh, const uint8_t* renderParams);
void __cdecl RenderPreviewHintGhostIfActive();
void __cdecl RenderColoredHintGhostCube(
    void* d3dDev, const void* worldMat4x4, float halfExtent,
    const uint8_t* ws, uint8_t style, uint32_t customRgb,
    float opacityMul = 1.0f
); // style: 1=android hint, 2=java hint
void __cdecl ResetHintGhostState();

// Cube Distortion (graphics/cube_distortion.cpp)
void __cdecl BeginPlayerCubeDistortion(void* cube);
void __cdecl EndCubeDistortion();
void __cdecl BeginGhostCubeDistortion(void* worldScreen);
void __cdecl ResetCubeDistortionState();

// Finish Effects (graphics/finish_effects.cpp)
void __cdecl ResetCustomFinishEffectState();

// Motion Blur (graphics/motion_blur.cpp)
extern uint8_t g_motionBlurCaptureActive;
void __cdecl MotionBlur_PushEntity(const void* entityPtr, bool isDynamic, bool isCube = false);
void __cdecl MotionBlur_PopEntity();
struct MotionBlurEntityScope {
    bool pushed = false;
    MotionBlurEntityScope(const void* entityPtr, bool isDynamic, bool isCube = false) {
        if (g_motionBlurCaptureActive != 0u && entityPtr != nullptr) {
            MotionBlur_PushEntity(entityPtr, isDynamic, isCube);
            pushed = true;
        }
    }
    ~MotionBlurEntityScope() {
        if (pushed) {
            MotionBlur_PopEntity();
        }
    }
    MotionBlurEntityScope(const MotionBlurEntityScope&) = delete;
    MotionBlurEntityScope& operator=(const MotionBlurEntityScope&) = delete;
};
void __cdecl MotionBlur_RecordSubMeshDraw(void* d3dDev, const uint8_t* subMesh, const uint8_t* renderParams);
void __cdecl MotionBlur_RecordCubeProxyDraw(void* d3dDev, const uint8_t* cube, bool emitVelocity);
void __cdecl ResetMotionBlurHistory();
void __cdecl ResetMotionBlurEntity(const void* entityPtr);
void __cdecl ReleaseMotionBlurResources();

// Main Menu Graphics Live Preview (graphics/graphics_preview.cpp)
enum PreviewHoverKind : int {
    PREVIEW_HOVER_NONE = 0,
    PREVIEW_HOVER_LEVEL,
    PREVIEW_HOVER_EDGE_TIMER,
    PREVIEW_HOVER_THEME,
    PREVIEW_HOVER_TERRAIN,
    PREVIEW_HOVER_WALL_GRADIENT,
    PREVIEW_HOVER_PLANETS,
    PREVIEW_HOVER_STARS,
    PREVIEW_HOVER_PLAYER_CUBE,
    PREVIEW_HOVER_DARK_CUBE,
    PREVIEW_HOVER_CUBE_DISTORTION,
    PREVIEW_HOVER_PRISMS,
    PREVIEW_HOVER_MOVING_PLATFORMS,
    PREVIEW_HOVER_PLATFORM_BORDERS,
    PREVIEW_HOVER_FALLING_PLATFORMS,
    PREVIEW_HOVER_BUMPERS,
    PREVIEW_HOVER_SWITCHES,
    PREVIEW_HOVER_HINT_TILE,
    PREVIEW_HOVER_HINT_GHOST,
    PREVIEW_HOVER_CUBE_SHATTER,
    PREVIEW_HOVER_OVERLAP_EFFECT,
    PREVIEW_HOVER_SHRINKERS,
    PREVIEW_HOVER_FINISH_PLATFORM,
    PREVIEW_HOVER_FINISH_EFFECT,
    PREVIEW_HOVER_GHOST_PB,
    PREVIEW_HOVER_GHOST_ANY_PCT,
    PREVIEW_HOVER_GHOST_100_PCT,
    PREVIEW_HOVER_GHOST_EDGE_TIMER
};

bool    __cdecl IsGraphicsPreviewActive();
bool    __cdecl IsGraphicsPreviewLoading();
bool    __cdecl IsGraphicsPreviewFileValid();
bool    __cdecl IsGraphicsPreviewGhostActive();
bool    __cdecl IsGraphicsPreviewHoveringCubeDistortion();
bool    __cdecl IsGraphicsPreviewHoveringOverlapEffect();
bool    __cdecl IsGraphicsPreviewHoveringEdgeTimer();
bool    __cdecl IsGraphicsPreviewHoveringGhostEdgeTimer();
int32_t __cdecl GetGraphicsPreviewGhostEdgeTimerTicks();
uint8_t __cdecl GetEffectiveGhostSlotStyle(int slotIdx);
uint8_t __cdecl GetEffectiveEdgeTimerMode();
void    __cdecl SetGraphicsPreviewHoverState(
    bool inMainGraphics, PreviewHoverKind hoveredKind, bool popupOpen,
    PreviewHoverKind popupKind, bool popupSlotVisible, int popupHighlight,
    bool inMainGhost = false
);
void    __cdecl OnGraphicsPreviewThemeChanged();
void    __cdecl TriggerGraphicsPreviewFinishEffect();
void    __cdecl TriggerGraphicsPreviewCubeShatter();
void    __cdecl UnloadGraphicsPreviewIfActive();
void    __cdecl ApplyGraphicsPreviewThemeOverrides(CustomThemeSettings* eff);
void    __cdecl ResetPreviewCubeFxWhiteFlash();

// Graphics FX runtime (graphics/graphics_fx_runtime.cpp)
extern uint8_t g_graphicsLoaded;
extern float   g_prismOverrideSec;
extern int32_t g_aaLevels[5];
extern int     g_aaLevelCount;
void ProbeSupportedAaLevels();
void SyncCubeScreenEffectNow(uint8_t* sm);
void SyncGraphicsRuntime(uint8_t* sm, bool forceAaReset);
void TriggerPrismVfxPreviewInternal();

} // namespace edgemod
