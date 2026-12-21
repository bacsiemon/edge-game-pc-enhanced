# Antislop & Source Code Audit 002 Follow-Up Report (2026-12-21)

Applies all 42 approved findings (`Task A` through `Task G`) from `anti-slop/audit-002-2026-12-21.md` in small, independently verified batches.

## Completed Tasks

- **Task A (`1-6`) End-User Copy & Tooltip**: Replaced 3 em dashes, trimmed boldface density in the Ghosts bullet, updated Turbo Mode ghost wording in `README.md`, and fixed the missing article in `dll/menus/options/options_tooltips.cpp:62`.
- **Task B (`7-18`) Technical Docs**: Replaced 9 em dashes across `docs/MEMORY_MAP.md`, `docs/OPTIONS_UI.md`, and `docs/RESEARCH_NOTES.md`; corrected `docs/OPTIONS_UI.md` control counts to 17 toggles and 38 setting popups (+ 2 confirm popups); replaced `"seamlessly"` and fixed lowercase sentence start in `docs/MEMORY_MAP.md`.
- **Task C (`19-27`) Conversational, Inaccurate, & Stale Comments**: Replaced thinking-aloud scratchpad comments in `core_fixes.cpp` and `misc_gameplay.cpp`, corrected inverted `D3DBLEND` enum labels in `ui_scale_rt.cpp:176-179` without altering numeric arguments, removed 6 stale legacy `.py` script references, and aligned section numbers in `core_fixes.cpp` and `camera.cpp`.
- **Task D (`28-32`) Decorative Separator Banners**: Collapsed all 46 `// ------` banner blocks across 21 `.cpp` files into single plain comment lines (verified with `py build_dll.py --stage`).
- **Task E (`33-35`) Comment Tone & Buzzwords**: Replaced `"Seamlessly"` / `"seamless"` in `graphics_preview.cpp` and `menu_level_panels.cpp` and trimmed redundant `"cleanly"` adverbs in comments across 13 files (verified with `py build_dll.py --stage`).
- **Task F (`36-40`) Source Code Safety & Dead-Code Cleanup**:
  - Removed 5 unreachable `patchAddImm32` hooks (`0x4b3026..0x4b359d`) inside `[0x4b2d7b..0x4b37a3)` in `dll/menus/menu_layout.cpp` and updated `docs/MEMORY_MAP.md` hook count (`674 -> 669`).
  - Guarded `FreeLibrary(g_realXInput)` in `DllMain` (`DLL_PROCESS_DETACH`) with `lpvReserved == nullptr` in `dll/core/xinput_proxy.cpp`.
  - Guarded `std::ftell` (`sz <= 0`) and short `std::fread` reads in `dll/core/verify_dll.cpp`.
  - Removed 4 unused public functions (`IsGraphicsPreviewHoveringOverlapEffect`, `ComputeEdgeTimerZoomScale`, `IsCurrentMenuSlotPressed`, `ResetCategoryButtonsScroll`) and updated `docs/MEMORY_MAP.md:17` to reference `ComputeEdgeTimerZoomScaleAtPos`.
  - Removed the dead `if ...: pass` block in `tools/safe_disasm.py` (smoke-tested via `py tools/safe_disasm.py --func 0x4b2d7b --max-lines 5`).
- **Task G (`41-42`) Helper Deduplication**:
  - Replaced 3 local `GetD3DDevice()` wrappers in `dll/graphics/color_theme/` with `GetThemeD3DDevice()` from `theme_shared.h`.
  - Added header-only `dll/graphics/d3d_math_helpers.h` sharing `TransformPoint`, `TransformDir`, `Dot3`, `GetCameraEyeFromDevice`, and `CubeSymTable`/`GetCubeSymTable` across `cube_distortion.cpp`, `hint_ghost.cpp`, `pb_ghost.cpp`, `motion_blur.cpp`, `checkpoint_notif.cpp`, and `finish_vfx.cpp`.
  - Consolidated `RgbToRgbaOpaque` (3 copies across `menu_layout.cpp`, `menu_level_panels.cpp`, and `options_internal.h`) into `dll/menus/menus_api.h` and `EndsWithNoCase` (2 copies across `music_decoders.cpp` and `music_playlist.cpp`) into `dll/audio/music_api.h`.

## Build & Verification Evidence

- **Build**: `py build_dll.py --stage` succeeded with 0 compiler warnings (`50` tracked files modified, `+91 / -362` lines, plus `dll/graphics/d3d_math_helpers.h`).
- **Artifact**: `dll/build/XINPUT1_3.dll` (`1,376,768` bytes, SHA-256 `6b0ec9b4e4478894bf606b063ea98efd3ea1c5466fa39aaeb5c28b0e1a62ae0f`), copied to `releases/XINPUT1_3.dll`.
- **Exports**: 14 PE32 ordinals verified (including `2..8` and `100..103`).
- **Offline byte verification**: `EdgeMod_VerifyBuffer: 669 patches checked, 0 mismatches` against clean Steam `edge.exe`.
- **Tool check**: `py tools/safe_disasm.py --func 0x4b2d7b --max-lines 5` exited `0` with expected bounds `0x4b2870..0x4b37d7`.

## Delivery Gate (Final)

- **R-02 PASS**: 0 em dashes across all tracked source, tool, and markdown files; tooltip article and `MEMORY_MAP.md` capitalization fixed.
- **R-16 PASS**: 0 AI buzzwords (`seamless`/`seamlessly`, etc.) in prose and comments.
- **R-25 PASS**: `options_tooltips.cpp` contrast unchanged (`#3b3b3b` on `#ffffff`, 11.20:1 WCAG AA).
- **R-31 PASS**: 0 decorative separator banners, 0 stale `.py` refs, 0 thinking-aloud comments, 0 wrong blend enum labels, 0 redundant `"cleanly"` adverbs in `dll/` comments.
- **R-33 PASS**: `edge.exe` untouched; all runtime hooks live in C++.
- **R-35 PASS**: Built with x86 MSVC via `py build_dll.py --stage`, verified 14 PE32 exports and `669 patches checked, 0 mismatches`, and smoke-tested `tools/safe_disasm.py`.
- **R-36 / C-5 PASS**: `README.md` Turbo ghost description and `docs/OPTIONS_UI.md` control counts (`17` toggles, `38` setting popups + `2` confirm popups) match `options_catalog.cpp` and `MEMORY_MAP.md` matches the verified `669` hook count.
- **`antislop-code` Checklist PASS**: Tasks C-E modified comments only; technical workarounds, assembly layouts, and math notes preserved; remaining comments are concise and sentence-case.
- **`antislop-copywriting` Checklist PASS**: No fabricated facts, no em dashes, no buzzwords, reduced boldface density in `README.md`.
- **Untouched blocks (outside this C++ proxy DLL / docs audit)**: R-01, R-03..R-15, R-17..R-24, R-26..R-30, R-32, R-34, R-37..R-40, and Block 3 UI Liveliness dials (N/A).
