#ifdef __amigaos__

#include "platform_amiga_upscale.h"
#include "platform_amiga_panes.h"
#include "platform_amiga_windows.h"
#include "TextBlit.h"

#include <algorithm>
#include <cstring>
#include <memory>
#include <unordered_map>
#include <vector>

namespace Viceroy {
namespace {

constexpr int kWidth = 320;
constexpr int kHeight = 200;

SDL_Surface* g_frame = nullptr;
SDL_Renderer* g_renderer = nullptr;
SDL_Texture* g_small = nullptr; // large frame: 320x200 target for the interface
bool g_usingSmall = false;
bool g_overlay = false;
std::vector<Uint32> g_layer;    // pixels read back from g_small (ARGB)
SDL_Texture* g_tall = nullptr;  // the interface when it is higher than 200 lines
int g_tallRows = 0;
int g_rows = kHeight;           // lines the buffers below hold
int g_overlayRows = kHeight;    // lines of the interface now being drawn
std::vector<Uint32> g_shown;
std::vector<SDL_Rect> g_rects;
bool g_repaint = true;

// Smooth text: the game draws its usual letters into the 320x200 picture, and
// while that picture is enlarged the pixels they cover are replaced by blocks
// of window resolution: what was under the letter, blended with the smooth one.
struct SmoothText {
    SDL_Texture* texture = nullptr; // for drawing straight at window size
    std::vector<Uint32> pixels;     // ARGB
    int width = 0, height = 0;      // in picture pixels
};
std::unordered_map<SDL_Texture*, SmoothText> g_texts;
bool g_smoothWanted = false;
int g_scale = 1;              // window pixels per picture pixel
SDL_Window* g_logicalWindow = nullptr; // set with the logical size
int g_logicalW = 0, g_logicalH = 0;    // 0: the whole window
std::vector<Uint32> g_blocks; // g_scale x g_scale pixels for every picture pixel
std::vector<Uint32> g_after;  // picture pixel right after its text was drawn
std::vector<Uint32> g_stamp;  // equals g_pass where a block is valid
std::vector<Uint32> g_anchor; // the ink pixel a block belongs to
std::vector<Uint32> g_owner;  // which text a block came from
Uint32 g_serial = 0;
std::vector<Uint32> g_key;    // checksum of the block on screen, 0 for none
std::vector<Uint32> g_before, g_done;
Uint32 g_pass = 1;

Uint32 mix(Uint32 under, Uint32 over, Uint32 alpha) {
    const Uint32 keep = 256 - (alpha + (alpha >> 7));
    const Uint32 take = 256 - keep;
    const Uint32 low = (((under & 0x00FF00FF) * keep + (over & 0x00FF00FF) * take) >> 8) & 0x00FF00FF;
    const Uint32 high = (((under >> 8) & 0x00FF00FF) * keep + ((over >> 8) & 0x00FF00FF) * take) & 0xFF00FF00;
    return low | high;
}

// The block to show for a picture pixel, or nullptr if something was drawn over
// the text since. Smooth edges reach pixels the original letter leaves alone,
// often plain wood that a window drawn later matches by chance, so their ink
// pixel has to be still there too, and still belong to the same text: the
// shadow of a later text has the same colour.
const Uint32* textBlock(int index, const Uint32* picture, int pitch) {
    auto unchanged = [&](int at) {
        const Uint32* row = reinterpret_cast<const Uint32*>(
            reinterpret_cast<const Uint8*>(picture) + at / kWidth * pitch);
        return g_stamp[at] == g_pass && g_after[at] == row[at % kWidth];
    };
    if (g_stamp[index] != g_pass || !unchanged(index) || !unchanged(g_anchor[index]) ||
        g_owner[g_anchor[index]] != g_owner[index]) {
        return nullptr;
    }
    return &g_blocks[static_cast<size_t>(index) * g_scale * g_scale];
}

// Reads the current render target, which must be g_small.
bool readSmall(SDL_Renderer* renderer) {
    return SDL_RenderReadPixels(renderer, nullptr, SDL_PIXELFORMAT_ARGB8888,
                                g_layer.data(), kWidth * 4) == 0;
}

// Where the finished frame goes: the window, or on MorphOS with Amiga windows
// the picture they show parts of.
SDL_Surface* screenSurface(SDL_Window* window) {
#ifdef __MORPHOS__
    if (amigaWindowed()) {
        return amigaPanesSurface();
    }
#endif
    return SDL_GetWindowSurface(window);
}

void showRects(SDL_Window* window, const SDL_Rect* rects, int count) {
#ifdef __MORPHOS__
    if (amigaWindowed()) {
        amigaPanesShow(rects, count);
        return;
    }
#endif
    SDL_UpdateWindowSurfaceRects(window, rects, count);
}

} // namespace

SDL_Renderer* amigaCreateUpscaledRenderer(SDL_Window* window, bool largeFrame) {
    // A window surface blocks SDL_CreateRenderer, so decide before asking for it.
    int width = 0, height = 0;
    SDL_GetWindowSize(window, &width, &height);
    if (!g_logicalW && (width < kWidth * 2 || height < kHeight * 2)) {
        return nullptr;
    }
    SDL_Surface* screen = screenSurface(window);
    if (!screen || screen->format->BytesPerPixel != 4) {
        SDL_DestroyWindowSurface(window);
        return nullptr;
    }
#ifdef __MORPHOS__
    if (amigaWindowed()) { // the hidden SDL window says nothing about the size
        width = screen->w;
        height = screen->h;
    }
#endif
    const int frameW = largeFrame ? width : kWidth;
    const int frameH = largeFrame ? height : kHeight;
    g_frame = SDL_CreateRGBSurfaceWithFormat(0, frameW, frameH, 32, screen->format->format);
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
    if (largeFrame) {
        g_small = SDL_CreateTexture(g_renderer, SDL_PIXELFORMAT_ARGB8888,
                                    SDL_TEXTUREACCESS_TARGET, kWidth, kHeight);
        g_layer.assign(kWidth * kHeight, 0);
    }
    g_shown.assign(static_cast<size_t>(frameW) * frameH, 0);
    if (!g_logicalW) {
        g_scale = std::max(1, std::min(width / kWidth, height / kHeight));
    }
    g_blocks.assign(static_cast<size_t>(kWidth) * g_rows * g_scale * g_scale, 0);
    g_after.assign(kWidth * kHeight, 0);
    g_stamp.assign(kWidth * kHeight, 0);
    g_anchor.assign(kWidth * kHeight, 0);
    g_owner.assign(kWidth * kHeight, 0);
    g_key.assign(kWidth * kHeight, 0);
    g_rects.resize(frameH);
    g_repaint = true;
    return g_renderer;
}

bool amigaLargeFrame() {
    return g_small != nullptr;
}

void amigaUseSmallFrame(SDL_Renderer* renderer, bool small) {
    if (!g_small || renderer != g_renderer) {
        return;
    }
    if (small != g_usingSmall) {
        g_usingSmall = small;
        g_repaint = true;
    }
    SDL_SetRenderTarget(renderer, small ? g_small : nullptr);
}

bool amigaOverlayActive() {
    return g_overlay;
}

void amigaOverlayBegin(SDL_Renderer* renderer, int rows) {
    g_overlay = true;
    g_overlayRows = std::max(rows, kHeight);
    SDL_Texture* target = g_small;
    if (g_overlayRows > kHeight) {
        if (g_overlayRows != g_tallRows) {
            if (g_tall) SDL_DestroyTexture(g_tall);
            g_tall = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ARGB8888,
                                       SDL_TEXTUREACCESS_TARGET, kWidth, g_overlayRows);
            g_tallRows = g_tall ? g_overlayRows : 0;
        }
        if (g_tall) {
            target = g_tall;
        } else {
            g_overlayRows = kHeight;
        }
    }
    if (g_overlayRows > g_rows) { // the buffers only grow
        g_rows = g_overlayRows;
        const size_t pixels = static_cast<size_t>(kWidth) * g_rows;
        g_layer.resize(pixels, 0);
        g_blocks.resize(pixels * g_scale * g_scale, 0);
        g_after.resize(pixels, 0);
        g_stamp.resize(pixels, 0);
        g_anchor.resize(pixels, 0);
        g_owner.resize(pixels, 0);
        g_key.resize(pixels, 0);
    }
    SDL_SetRenderTarget(renderer, target);
    SDL_SetRenderDrawColor(renderer, 0, 0, 0, 0);
    SDL_RenderClear(renderer);
}

void amigaOverlayEnd(SDL_Renderer* renderer) {
    g_overlay = false;
    const bool read = readSmall(renderer);
    SDL_SetRenderTarget(renderer, nullptr);
    SDL_RenderFlush(renderer); // the map must be in the frame before we write over it
    if (!read) {
        return;
    }
    const int scale = g_logicalW ? g_scale : std::max(1, std::min(g_frame->w / kWidth, g_frame->h / kHeight));
    // in windows the side panel stands at the right edge of the map window
    const int sideShift = g_logicalW ? std::max(0, g_logicalW - kWidth * scale) : 0;
    const int sideStart = kWidth - kWidth / 4;
    for (int y = 0; y < g_overlayRows && (y + 1) * scale <= g_frame->h; ++y) {
        const Uint32* src = &g_layer[static_cast<size_t>(y) * kWidth];
        for (int x = 0; x < kWidth;) {
            if (!(src[x] >> 24)) { // nothing drawn: the map stays visible
                ++x;
                continue;
            }
            const int first = x;
            const int limit = first < sideStart ? sideStart : kWidth;
            Uint8* row = static_cast<Uint8*>(g_frame->pixels) + y * scale * g_frame->pitch +
                         (first * scale + (first >= sideStart ? sideShift : 0)) * 4;
            Uint32* out = reinterpret_cast<Uint32*>(row);
            for (; x < limit && (src[x] >> 24); ++x) {
                Uint32 pixel = src[x];
                if (g_frame->format->format != SDL_PIXELFORMAT_ARGB8888 &&
                    g_frame->format->format != SDL_PIXELFORMAT_RGB888) {
                    pixel = SDL_MapRGB(g_frame->format, (pixel >> 16) & 255,
                                       (pixel >> 8) & 255, pixel & 255);
                }
                for (int i = 0; i < scale; ++i) *out++ = pixel;
            }
            const size_t bytes = static_cast<size_t>(x - first) * scale * 4;
            for (int i = 1; i < scale; ++i) std::memcpy(row + i * g_frame->pitch, row, bytes);
            for (int at = first; at < x; ++at) {
                const Uint32* block = textBlock(y * kWidth + at, g_layer.data(), kWidth * 4);
                if (!block || scale != g_scale) continue;
                for (int by = 0; by < scale; ++by) {
                    Uint32* line = reinterpret_cast<Uint32*>(row + by * g_frame->pitch) + (at - first) * scale;
                    for (int bx = 0; bx < scale; ++bx) {
                        Uint32 p = block[by * scale + bx];
                        if (g_frame->format->format != SDL_PIXELFORMAT_ARGB8888 &&
                            g_frame->format->format != SDL_PIXELFORMAT_RGB888) {
                            p = SDL_MapRGB(g_frame->format, (p >> 16) & 255, (p >> 8) & 255, p & 255);
                        }
                        line[bx] = p;
                    }
                }
            }
        }
    }
    ++g_pass;
}

void amigaSetSmoothFonts(bool enabled) {
    g_smoothWanted = enabled;
}

bool amigaSmoothText() {
    return g_smoothWanted && g_scale >= 2;
}

SDL_Texture* createTextTexture(SDL_Renderer* renderer, const Colonize::Font& font,
                               const std::string& text, const Colonize::TextRenderOptions& options,
                               const Colonize::RenderedText& rendered) {
    SDL_Texture* texture = SDLUtil::createTextureFromRenderedText(renderer, rendered);
    if (!texture) {
        return nullptr;
    }
    const auto old = g_texts.find(texture); // the address of a destroyed texture
    if (old != g_texts.end()) {
        if (old->second.texture) SDL_DestroyTexture(old->second.texture);
        g_texts.erase(old);
    }
    if (!g_smoothWanted || renderer != g_renderer || g_scale < 2) {
        return texture;
    }
    Colonize::TextRenderOptions smooth = options;
    smooth.smoothScale = g_scale;
    const Colonize::RenderedText hi = font.renderText(text, smooth);
    if (hi.pixelScale != g_scale) {
        return texture;
    }
    SmoothText entry;
    entry.width = hi.width;
    entry.height = hi.height;
    entry.pixels.reserve(hi.pixels.size());
    for (const auto& p : hi.pixels) {
        entry.pixels.push_back(Uint32(p.a) << 24 | Uint32(p.r) << 16 | Uint32(p.g) << 8 | p.b);
    }
    if (g_small) { // dialogs over the map are drawn at window size
        entry.texture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ARGB8888,
                                          SDL_TEXTUREACCESS_STATIC, hi.width * g_scale, hi.height * g_scale);
        if (entry.texture) {
            SDL_UpdateTexture(entry.texture, nullptr, entry.pixels.data(), hi.width * g_scale * 4);
            SDL_SetTextureBlendMode(entry.texture, SDL_BLENDMODE_BLEND);
        }
    }
    g_texts.emplace(texture, std::move(entry));
    return texture;
}

void copyText(SDL_Renderer* renderer, SDL_Texture* texture, const SDL_Rect* src, const SDL_Rect* dst) {
    const auto found = renderer == g_renderer && dst ? g_texts.find(texture) : g_texts.end();
    if (found == g_texts.end()) {
        SDL_RenderCopy(renderer, texture, src, dst);
        return;
    }
    const SmoothText& text = found->second;
    SDL_Texture* target = SDL_GetRenderTarget(renderer);
    if (!target && g_small) { // drawing at window size
        if (text.texture && dst->w == text.width * g_scale && dst->h == text.height * g_scale) {
            SDL_RenderCopy(renderer, text.texture, nullptr, dst);
        } else {
            SDL_RenderCopy(renderer, texture, src, dst);
        }
        return;
    }
    SDL_Rect area{0, 0, kWidth, target && target == g_tall ? g_tallRows : kHeight}, visible;
    if (SDL_RenderIsClipEnabled(renderer)) {
        SDL_Rect clip;
        SDL_RenderGetClipRect(renderer, &clip);
        SDL_IntersectRect(&area, &clip, &area);
    }
    if (dst->w != text.width || dst->h != text.height || !SDL_IntersectRect(&area, dst, &visible)) {
        SDL_RenderCopy(renderer, texture, src, dst);
        return;
    }
    const Uint32 format = target ? SDL_PIXELFORMAT_ARGB8888 : g_frame->format->format;
    const size_t count = static_cast<size_t>(visible.w) * visible.h;
    g_before.resize(count);
    g_done.resize(count);
    SDL_RenderReadPixels(renderer, &visible, format, g_before.data(), visible.w * 4);
    SDL_RenderCopy(renderer, texture, src, dst);
    SDL_RenderReadPixels(renderer, &visible, format, g_done.data(), visible.w * 4);

    const bool plain = format == SDL_PIXELFORMAT_ARGB8888 || format == SDL_PIXELFORMAT_RGB888;
    const int stride = text.width * g_scale;
    auto ink = [&](int x, int y) {
        return x >= 0 && y >= 0 && x < visible.w && y < visible.h &&
               g_before[static_cast<size_t>(y) * visible.w + x] != g_done[static_cast<size_t>(y) * visible.w + x];
    };
    ++g_serial;
    for (int y = 0; y < visible.h; ++y) {
        for (int x = 0; x < visible.w; ++x) {
            const int index = (visible.y + y) * kWidth + visible.x + x;
            const Uint32 before = g_before[static_cast<size_t>(y) * visible.w + x];
            const Uint32* hi = &text.pixels[static_cast<size_t>((visible.y - dst->y + y) * g_scale) * stride +
                                            (visible.x - dst->x + x) * g_scale];
            Uint32* block = &g_blocks[static_cast<size_t>(index) * g_scale * g_scale];
            // letters drawn over earlier ones keep the earlier smooth shapes
            const bool stacked = g_stamp[index] == g_pass && g_after[index] == before;
            int anchor = ink(x, y) ? index : -1;
            if (anchor < 0) {
                Uint32 any = 0;
                for (int by = 0; by < g_scale && !any; ++by)
                    for (int bx = 0; bx < g_scale && !any; ++bx) any = hi[by * stride + bx] >> 24;
                if (!any) continue;
                // evenly spaced letters may reach two pixels sideways from the original ones
                for (int d = 0; d < 14 && anchor < 0; ++d) {
                    static constexpr int dx[] = {-1, 1, 0, 0, -1, 1, -1, 1, -2, 2, -2, 2, -2, 2};
                    static constexpr int dy[] = {0, 0, -1, 1, -1, -1, 1, 1, 0, 0, -1, -1, 1, 1};
                    if (ink(x + dx[d], y + dy[d])) anchor = index + dy[d] * kWidth + dx[d];
                }
                if (anchor < 0) continue;
            }
            if (!stacked) {
                std::fill(block, block + g_scale * g_scale, before);
                g_owner[index] = g_serial;
            }
            g_anchor[index] = anchor;
            for (int by = 0; by < g_scale; ++by) {
                for (int bx = 0; bx < g_scale; ++bx) {
                    const Uint32 pixel = hi[by * stride + bx];
                    if (!(pixel >> 24)) continue;
                    const Uint32 colour = plain ? pixel
                        : SDL_MapRGB(g_frame->format, (pixel >> 16) & 255, (pixel >> 8) & 255, pixel & 255);
                    block[by * g_scale + bx] = mix(block[by * g_scale + bx], colour, pixel >> 24);
                }
            }
            g_stamp[index] = g_pass;
            g_after[index] = g_done[static_cast<size_t>(y) * visible.w + x];
        }
    }
}

SDL_Rect amigaToWindow(SDL_Renderer* renderer, const SDL_Rect& rect) {
    // the 320x200 picture and what is drawn over a large frame get enlarged
    SDL_Texture* target = renderer == g_renderer ? SDL_GetRenderTarget(renderer) : nullptr;
    const bool enlarged = renderer == g_renderer && (!g_small || target == g_small || (g_tall && target == g_tall));
    const int scale = enlarged ? g_scale : 1;
    return SDL_Rect{rect.x * scale, rect.y * scale, rect.w * scale, rect.h * scale};
}

void amigaInvalidateUpscaled() {
    g_repaint = true;
}

void amigaSetLogicalSize(SDL_Window* window, int width, int height, int scale) {
    g_logicalWindow = window;
    g_logicalW = width;
    g_logicalH = height;
    g_scale = scale;
    g_repaint = true;
}

int amigaOutputSize(SDL_Renderer* renderer, int* width, int* height) {
    if (g_logicalW && renderer == g_renderer && !SDL_GetRenderTarget(renderer)) {
        if (width) *width = g_logicalW;
        if (height) *height = g_logicalH;
        return 0;
    }
    return SDL_GetRendererOutputSize(renderer, width, height);
}

void amigaWindowSize(SDL_Window* window, int* width, int* height) {
    if (g_logicalW && window == g_logicalWindow) {
        if (width) *width = g_logicalW;
        if (height) *height = g_logicalH;
        return;
    }
    SDL_GetWindowSize(window, width, height);
}

namespace {

// Text blocks and smooth letters are made for one scale.
void setScale(int scale) {
    if (scale == g_scale) {
        return;
    }
    for (auto& text : g_texts) {
        if (text.second.texture) SDL_DestroyTexture(text.second.texture);
    }
    g_texts.clear(); // the text cache is emptied on resize and renders them again
    g_scale = scale;
    g_blocks.assign(static_cast<size_t>(kWidth) * g_rows * scale * scale, 0);
    g_stamp.assign(kWidth * g_rows, 0);
    g_key.assign(kWidth * g_rows, 0);
    g_repaint = true;
}

} // namespace

void amigaSnapWindow(SDL_Window* window, Sint32& width, Sint32& height) {
    if (!g_renderer || g_small || g_logicalW) {
        return;
    }
    // the nearest size, but no larger than the screen holds
    int scale = std::min<int>((width + kWidth / 2) / kWidth, (height + kHeight / 2) / kHeight);
    SDL_Rect screen;
    if (SDL_GetDisplayUsableBounds(SDL_GetWindowDisplayIndex(window), &screen) == 0) {
        scale = std::min(scale, std::min(screen.w / kWidth, screen.h / kHeight));
    }
    scale = std::max(scale, 2);
    if (width != scale * kWidth || height != scale * kHeight) {
        width = scale * kWidth;
        height = scale * kHeight;
        SDL_SetWindowSize(window, width, height);
    }
    setScale(scale);
}

bool amigaPresentUpscaled(SDL_Window* window, SDL_Renderer* renderer) {
    if (!g_renderer || renderer != g_renderer) {
        return false;
    }
    SDL_RenderFlush(renderer);
    SDL_Surface* screen = screenSurface(window);
    if (!screen || screen->format->BytesPerPixel != 4) {
        return true;
    }

    const bool picture = g_usingSmall || !g_small; // else the frame is at window size
    const Uint8* pixels = static_cast<const Uint8*>(g_frame->pixels);
    int width = g_frame->w, height = g_frame->h, pitch = g_frame->pitch;
    if (g_usingSmall) {
        if (!readSmall(renderer)) {
            return true;
        }
        const bool sameFormat = screen->format->format == SDL_PIXELFORMAT_ARGB8888 ||
                                screen->format->format == SDL_PIXELFORMAT_RGB888;
        if (!sameFormat) {
            std::vector<Uint8> valid(kWidth * kHeight);
            for (int i = 0; i < kWidth * kHeight; ++i) {
                valid[i] = textBlock(i, g_layer.data(), kWidth * 4) != nullptr;
            }
            for (int i = 0; i < kWidth * kHeight; ++i) {
                if (!valid[i]) g_stamp[i] = 0;
                Uint32& p = g_layer[i];
                Uint32* block = &g_blocks[static_cast<size_t>(i) * g_scale * g_scale];
                const bool text = valid[i];
                p = SDL_MapRGB(screen->format, (p >> 16) & 255, (p >> 8) & 255, p & 255);
                if (!text) continue;
                for (int k = 0; k < g_scale * g_scale; ++k) {
                    const Uint32 c = block[k];
                    block[k] = SDL_MapRGB(screen->format, (c >> 16) & 255, (c >> 8) & 255, c & 255);
                }
                g_after[i] = p;
            }
        }
        pixels = reinterpret_cast<const Uint8*>(g_layer.data());
        width = kWidth;
        height = kHeight;
        pitch = kWidth * 4;
    }
    const int scale = g_logicalW && g_usingSmall ? g_scale : std::min(screen->w / width, screen->h / height);
    if (scale < 1) {
        return true;
    }
    int used = width, usedRows = height;
    if (g_logicalW && !g_usingSmall) {
        used = std::min(width, g_logicalW);
        usedRows = std::min(height, g_logicalH);
    }

    // what the picture does not cover holds whatever was on the screen before
    const bool wipe = g_repaint && !g_logicalW &&
                      (screen->w > used * scale || screen->h > usedRows * scale);
    if (wipe) {
        SDL_FillRect(screen, nullptr, SDL_MapRGB(screen->format, 0, 0, 0));
    }
    SDL_Rect* rects = g_rects.data();
    int count = 0;
    for (int y = 0; y < usedRows; ++y) {
        const Uint32* src = reinterpret_cast<const Uint32*>(pixels + y * pitch);
        Uint32* shown = &g_shown[static_cast<size_t>(y) * width];
        // only the changed span of the row is scaled and sent to the screen
        int first = 0, last = used - 1;
        Uint32 keys[kWidth];
        const bool texts = picture && scale == g_scale && scale > 1;
        if (texts) {
            for (int x = 0; x < width; ++x) {
                const Uint32* block = textBlock(y * kWidth + x, reinterpret_cast<const Uint32*>(pixels), pitch);
                Uint32 key = 0;
                if (block) {
                    key = 2166136261u;
                    for (int k = 0; k < scale * scale; ++k) key = (key ^ block[k]) * 16777619u;
                    key |= 1;
                }
                keys[x] = key;
            }
        }
        if (!g_repaint) {
            auto same = [&](int x) {
                return src[x] == shown[x] && (!picture || g_key[y * kWidth + x] == (texts ? keys[x] : 0));
            };
            while (first < used && same(first)) ++first;
            if (first == used) continue;
            while (same(last)) --last;
        }
        if (picture) {
            for (int x = first; x <= last; ++x) g_key[y * kWidth + x] = texts ? keys[x] : 0;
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
        if (texts) {
            for (int x = first; x <= last; ++x) {
                if (!keys[x]) continue;
                const Uint32* block = textBlock(y * kWidth + x, reinterpret_cast<const Uint32*>(pixels), pitch);
                for (int by = 0; by < scale; ++by) {
                    std::memcpy(row + by * screen->pitch + (x - first) * scale * 4,
                                block + by * scale, static_cast<size_t>(scale) * 4);
                }
            }
        }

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
    if (picture) {
        ++g_pass;
    }
    if (wipe) {
        SDL_UpdateWindowSurface(window);
    } else if (count) {
        showRects(window, rects, count);
    }
    return true;
}

} // namespace Viceroy

#endif
