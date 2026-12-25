#pragma once

#include "platform_amiga_upscale.h"

// In Amiga windows the game lays itself out for what the windows show, which
// is smaller than the SDL window behind them. Included after all others by the
// files asking for those sizes.
#define SDL_GetRendererOutputSize Viceroy::amigaOutputSize
#define SDL_GetWindowSize Viceroy::amigaWindowSize
