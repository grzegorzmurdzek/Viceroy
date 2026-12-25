#include "LoadingScreen.h"

#include "AssetManager.h"
#include "FontManager.h"
#include "rendering/RenderUtils.h"

#include <algorithm>
#ifdef __amigaos__
#include "platform_amiga_sizes.h"
#endif

namespace Viceroy {

LoadingScreen::LoadingScreen(SDL_Renderer* renderer, const std::string& assetsPath,
                             std::shared_ptr<FontManager> fontManager)
    : _renderer(renderer),
      _fontManager(std::move(fontManager)),
      _assets(std::make_unique<AssetManager>()) {
    _assets->initialize(renderer, assetsPath);
    _assets->setDefaultPalette(_fontManager->getPalette());
}

LoadingScreen::~LoadingScreen() = default;

void LoadingScreen::draw(int percent) {
    int width = 0;
    int height = 0;
    if (SDL_GetRendererOutputSize(_renderer, &width, &height) != 0) {
        return;
    }
    // Lay out on the original 320x200 screen, then scale by whole steps.
    const int scale = std::max(1, std::min(width / 320, height / 200));
    const int left = (width - 320 * scale) / 2;
    const int top = (height - 200 * scale) / 2;
    auto box = [&](int x, int y, int w, int h, Uint8 r, Uint8 g, Uint8 b) {
        const SDL_Rect rect{left + x * scale, top + y * scale, w * scale, h * scale};
        SDL_SetRenderDrawColor(_renderer, r, g, b, 255);
        SDL_RenderFillRect(_renderer, &rect);
    };

    SDL_SetRenderDrawColor(_renderer, 0, 0, 0, 255);
    SDL_RenderClear(_renderer);

    // Wood panel with a bevelled frame, like the in-game dialogs
    constexpr int panelX = 60, panelY = 70, panelW = 200, panelH = 60;
    box(panelX - 2, panelY - 2, panelW + 4, panelH + 4, 40, 20, 8);
    box(panelX, panelY, panelW, panelH, 120, 76, 36);
    const auto wood = _assets->loadSpriteSheet("WOODTILE.SS");
    if (wood && wood->getSpriteCount() > 0 && wood->sprites[0].width > 0) {
        const CachedTexture& tile = wood->sprites[0];
        for (int y = 0; y < panelH; y += tile.height) {
            for (int x = 0; x < panelW; x += tile.width) {
                const int w = std::min(tile.width, panelW - x);
                const int h = std::min(tile.height, panelH - y);
                const SDL_Rect src{0, 0, w, h};
                const SDL_Rect dst{left + (panelX + x) * scale, top + (panelY + y) * scale,
                                   w * scale, h * scale};
                SDL_RenderCopy(_renderer, tile.texture, &src, &dst);
            }
        }
    }

    drawText(_renderer, _fontManager.get(), nullptr, "Loading...",
             left + 160 * scale, top + 82 * scale, SDL_Color{252, 220, 120, 255},
             FontType::Normal, TextAlign::Center,
             static_cast<float>(scale), static_cast<float>(scale),
             SDL_Color{0, 0, 0, 0}, SDL_Color{32, 16, 4, 255});

    constexpr int barX = 80, barY = 104, barW = 160, barH = 10;
    box(barX - 2, barY - 2, barW + 4, barH + 4, 216, 168, 76);
    box(barX - 1, barY - 1, barW + 2, barH + 2, 40, 20, 8);
    box(barX, barY, barW, barH, 64, 36, 16);
    const int filled = barW * std::clamp(percent, 0, 100) / 100;
    if (filled > 0) {
        box(barX, barY, filled, barH, 200, 144, 48);
        box(barX, barY, filled, 2, 252, 220, 120);
        box(barX, barY + barH - 2, filled, 2, 140, 92, 28);
    }
}

} // namespace Viceroy
