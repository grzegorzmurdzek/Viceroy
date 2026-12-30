#pragma once

#include <string>
#include <SDL.h>
#include <colonize/Font.h>
#include "RenderedTextTexture.h"

// Text textures and their copies to the screen go through here, so that the
// Amiga presentation can show smooth letters at the window's resolution.
namespace Viceroy {

#ifdef __amigaos__
SDL_Texture* createTextTexture(SDL_Renderer* renderer, const Colonize::Font& font,
                               const std::string& text, const Colonize::TextRenderOptions& options,
                               const Colonize::RenderedText& rendered);
void copyText(SDL_Renderer* renderer, SDL_Texture* texture, const SDL_Rect* src, const SDL_Rect* dst);
bool amigaSmoothText(); // letters are being smoothed at the window's resolution
#else
inline SDL_Texture* createTextTexture(SDL_Renderer* renderer, const Colonize::Font&,
                                      const std::string&, const Colonize::TextRenderOptions&,
                                      const Colonize::RenderedText& rendered) {
    return SDLUtil::createTextureFromRenderedText(renderer, rendered);
}
inline void copyText(SDL_Renderer* renderer, SDL_Texture* texture, const SDL_Rect* src,
                     const SDL_Rect* dst) {
    SDL_RenderCopy(renderer, texture, src, dst);
}
#endif

} // namespace Viceroy
