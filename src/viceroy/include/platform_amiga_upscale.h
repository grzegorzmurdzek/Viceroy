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
void amigaOverlayBegin(SDL_Renderer* renderer, int rows); // rows: 200 or more
void amigaOverlayEnd(SDL_Renderer* renderer);
// Between the two the sizes are those of the 320x200 layer, not of the screen.
bool amigaOverlayActive();
// Letters at window resolution (needs an upscaling renderer to matter).
void amigaSetSmoothFonts(bool enabled);
// A window the user has resized: brings it to a whole number of 320x200 pictures
// and enlarges by that from now on; width and height get the new size. Nothing
// happens for a large frame or Amiga windows.
void amigaSnapWindow(SDL_Window* window, Sint32& width, Sint32& height);
// Shows the frame; does nothing for any other renderer.
bool amigaPresentUpscaled(SDL_Window* window, SDL_Renderer* renderer);
// Where what is drawn at rect with the renderer as it is now lands in the window.
SDL_Rect amigaToWindow(SDL_Renderer* renderer, const SDL_Rect& rect);
// Repaint everything with the next frame (the window content may be gone).
void amigaInvalidateUpscaled();
// Amiga windows: the SDL window is as large as they may ever become, the game
// lays itself out for this size, a multiple of 320x200 or more. Set it before
// the renderer is created.
void amigaSetLogicalSize(SDL_Window* window, int width, int height, int scale);
// What SDL_GetRendererOutputSize and SDL_GetWindowSize answer, with that.
int amigaOutputSize(SDL_Renderer* renderer, int* width, int* height);
void amigaWindowSize(SDL_Window* window, int* width, int* height);

} // namespace Viceroy
