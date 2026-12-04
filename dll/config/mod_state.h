#pragma once

// Umbrella header aggregating core patching/ABI primitives, shared settings, and domain APIs.
// Prefer including the specific domain headers directly in new modules to minimize rebuilds.
#include "core/patch_registry.h"
#include "core/engine_abi.h"
#include "config/settings.h"
#include "audio/music_api.h"
#include "graphics/graphics_api.h"
#include "hud/hud_api.h"
#include "gameplay/gameplay_api.h"
#include "menus/menus_api.h"
