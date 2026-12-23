#pragma once

#include <SDL2/SDL.h>
#include <memory>
#include <string>

namespace Viceroy {

class AssetManager;
class FontManager;

/**
 * Wood-panel progress bar shown while the game loads on slow machines.
 * Needs the fonts and the default palette; the renderer is presented by the caller.
 */
class LoadingScreen {
public:
    LoadingScreen(SDL_Renderer* renderer, const std::string& assetsPath,
                  std::shared_ptr<FontManager> fontManager);
    ~LoadingScreen();

    /** Draw the panel with the bar filled to percent (0..100). */
    void draw(int percent);

private:
    SDL_Renderer* _renderer;
    std::shared_ptr<FontManager> _fontManager;
    std::unique_ptr<AssetManager> _assets;
};

} // namespace Viceroy
