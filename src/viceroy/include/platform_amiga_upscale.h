#pragma once

#include <SDL.h>

// Larger window sizes show the 320x200 picture enlarged. Drawing every sprite
// enlarged is far too slow with a software renderer, so the game draws at
// 320x200 and only the finished frame is scaled, changed rows only.
namespace Viceroy {

// Renderer drawing into a 320x200 buffer, or nullptr to render normally.
SDL_Renderer* amigaCreateUpscaledRenderer(SDL_Window* window);
// Shows the frame; does nothing for any other renderer.
bool amigaPresentUpscaled(SDL_Window* window, SDL_Renderer* renderer);
// Repaint everything with the next frame (the window content may be gone).
void amigaInvalidateUpscaled();

} // namespace Viceroy
