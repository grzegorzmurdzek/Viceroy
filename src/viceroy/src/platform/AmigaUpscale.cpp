#ifdef __amigaos__

#include "platform_amiga_upscale.h"

#include <algorithm>
#include <cstring>
#include <vector>

namespace Viceroy {
namespace {

constexpr int kWidth = 320;
constexpr int kHeight = 200;

SDL_Surface* g_frame = nullptr;
SDL_Renderer* g_renderer = nullptr;
std::vector<Uint32> g_shown;
bool g_repaint = true;

} // namespace

SDL_Renderer* amigaCreateUpscaledRenderer(SDL_Window* window) {
    // A window surface blocks SDL_CreateRenderer, so decide before asking for it.
    int width = 0, height = 0;
    SDL_GetWindowSize(window, &width, &height);
    if (width < kWidth * 2 || height < kHeight * 2) {
        return nullptr;
    }
    SDL_Surface* screen = SDL_GetWindowSurface(window);
    if (!screen || screen->format->BytesPerPixel != 4) {
        SDL_DestroyWindowSurface(window);
        return nullptr;
    }
    g_frame = SDL_CreateRGBSurfaceWithFormat(0, kWidth, kHeight, 32, screen->format->format);
    if (!g_frame) {
        SDL_DestroyWindowSurface(window);
        return nullptr;
    }
    g_renderer = SDL_CreateSoftwareRenderer(g_frame);
    if (!g_renderer) {
        SDL_FreeSurface(g_frame);
        g_frame = nullptr;
        SDL_DestroyWindowSurface(window);
        return nullptr;
    }
    g_shown.assign(kWidth * kHeight, 0);
    g_repaint = true;
    return g_renderer;
}

void amigaInvalidateUpscaled() {
    g_repaint = true;
}

bool amigaPresentUpscaled(SDL_Window* window, SDL_Renderer* renderer) {
    if (!g_renderer || renderer != g_renderer) {
        return false;
    }
    SDL_RenderFlush(renderer);
    SDL_Surface* screen = SDL_GetWindowSurface(window);
    if (!screen || screen->format->BytesPerPixel != 4) {
        return true;
    }
    const int scale = std::min(screen->w / kWidth, screen->h / kHeight);
    if (scale < 1) {
        return true;
    }

    SDL_Rect rects[kHeight];
    int count = 0;
    for (int y = 0; y < kHeight; ++y) {
        const Uint32* src = reinterpret_cast<const Uint32*>(
            static_cast<const Uint8*>(g_frame->pixels) + y * g_frame->pitch);
        Uint32* shown = &g_shown[static_cast<size_t>(y) * kWidth];
        // only the changed span of the row is scaled and sent to the screen
        int first = 0, last = kWidth - 1;
        if (!g_repaint) {
            while (first < kWidth && src[first] == shown[first]) ++first;
            if (first == kWidth) continue;
            while (src[last] == shown[last]) --last;
        }
        std::memcpy(shown + first, src + first, static_cast<size_t>(last - first + 1) * 4);

        Uint8* row = static_cast<Uint8*>(screen->pixels) + y * scale * screen->pitch + first * scale * 4;
        Uint32* out = reinterpret_cast<Uint32*>(row);
        for (int x = first; x <= last; ++x) {
            const Uint32 pixel = src[x];
            for (int i = 0; i < scale; ++i) *out++ = pixel;
        }
        const size_t bytes = static_cast<size_t>(last - first + 1) * scale * 4;
        for (int i = 1; i < scale; ++i) std::memcpy(row + i * screen->pitch, row, bytes);

        const SDL_Rect changed{first * scale, y * scale, (last - first + 1) * scale, scale};
        if (count && rects[count - 1].y + rects[count - 1].h == changed.y) {
            SDL_Rect merged;
            SDL_UnionRect(&rects[count - 1], &changed, &merged);
            rects[count - 1] = merged;
        } else {
            rects[count++] = changed;
        }
    }
    g_repaint = false;
    if (count) {
        SDL_UpdateWindowSurfaceRects(window, rects, count);
    }
    return true;
}

} // namespace Viceroy

#endif
