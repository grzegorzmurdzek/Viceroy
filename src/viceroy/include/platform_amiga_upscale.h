#pragma once

#include <SDL.h>

// Larger window sizes show the 320x200 picture enlarged. Drawing every sprite
// enlarged is far too slow with a software renderer, so the game draws at
// 320x200 and only the finished frame is scaled, changed rows only.
//
// To show more of the map ("large frame") the map screen is drawn at the full
// window size, and only its interface is drawn at 320x200 and enlarged over it,
// so lettering keeps its original size. All other screens stay at 320x200.
namespace Viceroy {

// Renderer drawing into an off-screen frame, or nullptr to render normally.
SDL_Renderer* amigaCreateUpscaledRenderer(SDL_Window* window, bool largeFrame);
bool amigaLargeFrame();
// With a large frame: draw the following frames at 320x200 or at window size.
void amigaUseSmallFrame(SDL_Renderer* renderer, bool small);
// Large frame only: what is drawn between these two is enlarged over the frame.
void amigaOverlayBegin(SDL_Renderer* renderer);
void amigaOverlayEnd(SDL_Renderer* renderer);
// Letters at window resolution (needs an upscaling renderer to matter).
void amigaSetSmoothFonts(bool enabled);
// Shows the frame; does nothing for any other renderer.
bool amigaPresentUpscaled(SDL_Window* window, SDL_Renderer* renderer);
// Repaint everything with the next frame (the window content may be gone).
void amigaInvalidateUpscaled();

} // namespace Viceroy
