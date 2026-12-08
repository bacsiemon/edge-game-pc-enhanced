cmake_minimum_required(VERSION 3.20)
project(edge_game_pc_enhanced LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if(NOT MSVC)
    message(FATAL_ERROR "This project targets 32-bit x86 MSVC (run from vcvarsall.bat x86 or via build_dll.py).")
endif()
if(NOT CMAKE_SIZEOF_VOID_P EQUAL 4)
    message(FATAL_ERROR "XINPUT1_3.dll must be built as 32-bit x86 (got pointer size ${CMAKE_SIZEOF_VOID_P}).")
endif()

# Static CRT (/MT) across all targets so XINPUT1_3.dll has zero VC++ runtime redistributable dependencies.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded")

# Place outputs directly in CMAKE_BINARY_DIR (dll/build) even on multi-config generators.
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}")
set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}")
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}")
foreach(cfg Debug Release RelWithDebInfo MinSizeRel)
    string(TOUPPER "${cfg}" cfg_upper)
    set(CMAKE_RUNTIME_OUTPUT_DIRECTORY_${cfg_upper} "${CMAKE_BINARY_DIR}")
    set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY_${cfg_upper} "${CMAKE_BINARY_DIR}")
    set(CMAKE_LIBRARY_OUTPUT_DIRECTORY_${cfg_upper} "${CMAKE_BINARY_DIR}")
endforeach()

set(EDGE_MOD_SOURCES
    # Core proxy & fixes
    dll/core/xinput_proxy.cpp
    dll/core/core_fixes.cpp
    dll/core/xinput1_3.def

    # Config & persistence
    dll/config/settings_io.cpp

    # Audio
    dll/audio/music_playlist.cpp
    dll/audio/midi_synth.cpp
    dll/audio/music_decoders.cpp
    dll/audio/custom_sfx_player.cpp

    # Gameplay
    dll/gameplay/camera.cpp
    dll/gameplay/checkpoint_notif.cpp
    dll/gameplay/misc_gameplay.cpp
    dll/gameplay/leaderboards.cpp
    dll/gameplay/turbo_mode.cpp
    dll/gameplay/pb_ghost.cpp
    dll/gameplay/custom_categories/categories_loader.cpp
    dll/gameplay/custom_categories/categories_hooks.cpp

    # Graphics & visual themes
    dll/graphics/display_mode.cpp
    dll/graphics/ui_scale_rt.cpp
    dll/graphics/graphics_fx_runtime.cpp
    dll/graphics/motion_blur.cpp
    dll/graphics/cube_distortion.cpp
    dll/graphics/finish/finish_platforms.cpp
    dll/graphics/finish/finish_vfx.cpp
    dll/graphics/hint_ghost.cpp
    dll/graphics/graphics_preview.cpp
    dll/graphics/color_theme/theme_core.cpp
    dll/graphics/color_theme/theme_world.cpp
    dll/graphics/color_theme/theme_bumpers.cpp
    dll/graphics/color_theme/theme_platforms_switches.cpp
    dll/graphics/color_theme/theme_cubes.cpp

    # HUD
    dll/hud/hud_layout.cpp
    dll/hud/hud_timer.cpp
    dll/hud/hud_prism_counter.cpp
    dll/hud/hud_speedometer.cpp
    dll/hud/minimap.cpp
    dll/hud/edge_timer.cpp

    # Menus & UI smoothing
    dll/menus/menu_hover.cpp
    dll/menus/menu_layout.cpp
    dll/menus/menu_level_panels.cpp
    dll/menus/category_buttons.cpp
    dll/menus/options/options_catalog.cpp
    dll/menus/options/options_popups.cpp
    dll/menus/options/options_sliders.cpp
    dll/menus/options/options_tooltips.cpp
    dll/menus/options/options_widgets.cpp
    dll/menus/options/options_main_hooks.cpp
    dll/menus/options/options_pause_hooks.cpp
    dll/menus/smooth/smooth_core.cpp
    dll/menus/smooth/smooth_transitions.cpp
    dll/menus/smooth/smooth_menus.cpp
    dll/menus/smooth/smooth_debrief.cpp
    dll/menus/smooth/smooth_world_hud.cpp
)

add_library(XINPUT1_3 SHARED ${EDGE_MOD_SOURCES})
set_target_properties(XINPUT1_3 PROPERTIES
    OUTPUT_NAME "XINPUT1_3"
    PREFIX ""
)
target_include_directories(XINPUT1_3 PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/dll")
target_compile_options(XINPUT1_3 PRIVATE /O2 /arch:SSE2 /EHsc /W3 /nologo)
target_link_libraries(XINPUT1_3 PRIVATE user32 ole32)

add_executable(verify_dll dll/core/verify_dll.cpp)
target_compile_options(verify_dll PRIVATE /O2 /EHsc /W3 /nologo)
