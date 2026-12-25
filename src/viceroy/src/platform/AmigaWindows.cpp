#ifdef __amigaos__

#include "platform_amiga_windows.h"
#include "platform_amiga_upscale.h"
#include "screens/GameScreen.h"
#include "widgets/GameMenu.h"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

#ifndef __MORPHOS__
// The windows themselves are made by our SDL driver (SDL_os3panes.h there).
extern "C" {
typedef struct SDL_OS3_Pane {
    int id;
    int kind;
    int x, y, w, h;
    int left, top;
    const char* title;
} SDL_OS3_Pane;
int SDL_OS3_StartPanes(int own_screen, const Uint32* backdrop, int backdrop_w, int backdrop_h, const char* title);
void SDL_OS3_PaneSpace(int* width, int* height, int* top, int* border_x, int* border_top, int* border_bottom);
void SDL_OS3_SetPanes(SDL_Window* window, const SDL_OS3_Pane* panes, int count);
int SDL_OS3_PaneSize(int id, int* width, int* height);
void SDL_OS3_PaneMinimum(int width, int height);
void SDL_OS3_SetScreenTitle(const char* title);
typedef struct SDL_OS3_Menu {
    int kind;
    const char* label;
    const char* key;
    int enabled;
    int code;
} SDL_OS3_Menu;
void SDL_OS3_SetMenus(const SDL_OS3_Menu* entries, int count);
}
#endif

namespace Viceroy {
namespace {

enum PaneKind { View = 0, Popup = 1, Compass = 2, Sized = 3 };
enum PaneId { Whole = 1, Map, SmallMap, Info, Arrows, FirstPopup = 20 };
enum MenuKind { MenuTitle = 0, MenuEntry = 1 };
void* const kMenuEvent = reinterpret_cast<void*>(0x4D454E55); // SDL_OS3_MENU_EVENT

struct PopupRect {
    SDL_Rect rect; // window pixels
    bool framed;
};

bool g_windowed = false;
std::vector<PopupRect> g_popups;
std::string g_layout; // what the windows were last made from
std::string g_menus;  // and the menus
int g_n = 1;                        // window pixels per picture pixel
int g_logicalW = 0, g_logicalH = 0; // what the game lays itself out for
int g_canvasW = 0, g_canvasH = 0;   // the most that can ever be
int g_mapW = 0, g_mapH = 0;         // the map window, as large as last seen

// ---- the background picture of the Amiga original --------------------------

std::vector<uint8_t> readFile(const std::string& path) {
    std::vector<uint8_t> data;
    if (FILE* file = std::fopen(path.c_str(), "rb")) {
        uint8_t buffer[4096];
        size_t got;
        while ((got = std::fread(buffer, 1, sizeof buffer, file)) > 0 && data.size() < 1000000) {
            data.insert(data.end(), buffer, buffer + got);
        }
        std::fclose(file);
    }
    return data;
}

// Rob Northen's packer, method 1: Huffman coded runs and copies. Empty when the
// data is not of that kind or damaged (the checksum tells).
class RncReader {
public:
    explicit RncReader(const std::vector<uint8_t>& packed) : _data(packed) {}

    std::vector<uint8_t> unpack() {
        if (_data.size() < 20 || _data[0] != 'R' || _data[1] != 'N' || _data[2] != 'C' || _data[3] != 1) {
            return {};
        }
        const size_t size = (size_t(_data[4]) << 24) | (_data[5] << 16) | (_data[6] << 8) | _data[7];
        if (size > 1000000) return {};
        const unsigned checksum = (_data[12] << 8) | _data[13];
        _data.resize(_data.size() + 8, 0);
        _pos = 18;
        _bits = word(_pos);
        _count = 16;
        skip(2);
        std::vector<uint8_t> out;
        out.reserve(size);
        while (out.size() < size && _pos < _data.size() - 4) {
            const Table literals = table(), distances = table(), lengths = table();
            int chunks = static_cast<int>(take(16));
            while (true) {
                const unsigned run = symbol(literals);
                if (run) {
                    if (_pos + run > _data.size() || out.size() + run > size) return {};
                    out.insert(out.end(), _data.begin() + _pos, _data.begin() + _pos + run);
                    _pos += run;
                    reload();
                }
                if (--chunks <= 0) break;
                const size_t back = symbol(distances) + 1;
                size_t length = symbol(lengths) + 2;
                if (back > out.size() || out.size() + length > size) return {};
                while (length--) out.push_back(out[out.size() - back]);
            }
        }
        unsigned crc = 0;
        for (const uint8_t byte : out) {
            crc ^= byte;
            for (int i = 0; i < 8; ++i) crc = (crc & 1) ? (crc >> 1) ^ 0xA001 : crc >> 1;
        }
        if (out.size() != size || crc != checksum) return {};
        return out;
    }

private:
    struct Code {
        unsigned bits, length, value;
    };
    using Table = std::vector<Code>;

    uint32_t word(size_t at) const {
        return at + 1 < _data.size() ? _data[at] | (_data[at + 1] << 8) : 0;
    }
    void skip(int n) {
        _bits >>= n;
        _count -= n;
        if (_count < 16) {
            _pos += 2;
            _bits |= word(_pos) << _count;
            _count += 16;
        }
    }
    unsigned take(int n) {
        const unsigned value = _bits & ((1u << n) - 1);
        skip(n);
        return value;
    }
    void reload() { // after literal bytes: the buffer ends with what follows them
        _count -= 16;
        _bits &= (1u << _count) - 1;
        _bits |= word(_pos) << _count;
        _count += 16;
    }
    Table table() {
        Table codes;
        const unsigned count = take(5);
        std::vector<unsigned> lengths(count);
        unsigned longest = 0;
        for (unsigned& length : lengths) {
            length = take(4);
            longest = std::max(longest, length);
        }
        unsigned code = 0;
        for (unsigned length = 1; length <= longest; ++length, code <<= 1) {
            for (unsigned value = 0; value < count; ++value) {
                if (lengths[value] != length) continue;
                unsigned mirrored = 0;
                for (unsigned i = 0; i < length; ++i) mirrored |= ((code >> i) & 1) << (length - 1 - i);
                codes.push_back({mirrored, length, value});
                ++code;
            }
        }
        return codes;
    }
    unsigned symbol(const Table& codes) {
        for (const Code& code : codes) {
            if ((_bits & ((1u << code.length) - 1)) != code.bits) continue;
            skip(static_cast<int>(code.length));
            if (code.value < 2) return code.value;
            return (1u << (code.value - 1)) | take(static_cast<int>(code.value) - 1);
        }
        _pos = _data.size(); // damaged: stop
        return 0;
    }

    std::vector<uint8_t> _data;
    size_t _pos = 0;
    uint32_t _bits = 0;
    int _count = 0;
};

constexpr int kBackWidth = 320;
constexpr int kBackHeight = 256;

// Background.pik (five bitplanes one after another) and its colours, from the
// given drawer or the ones an installed or WHDLoad copy keeps them in.
std::vector<Uint32> loadBackdrop(std::string drawer) {
    if (drawer.empty()) return {};
    if (drawer.back() != '/' && drawer.back() != ':') drawer += '/';
    for (const char* sub : {"", "Exe/", "data/Exe/"}) {
        const std::vector<uint8_t> planes = RncReader(readFile(drawer + sub + "Background.pik")).unpack();
        const std::vector<uint8_t> palette = readFile(drawer + sub + "AGA.pal");
        const size_t row = kBackWidth / 8, plane = row * kBackHeight;
        if (planes.size() != plane * 5 || palette.size() < 32 * 4) continue;
        std::vector<Uint32> pixels(static_cast<size_t>(kBackWidth) * kBackHeight);
        for (size_t i = 0; i < pixels.size(); ++i) {
            const size_t at = i / 8, bit = 7 - i % 8;
            unsigned colour = 0;
            for (unsigned p = 0; p < 5; ++p) colour |= ((planes[p * plane + at] >> bit) & 1u) << p;
            const uint8_t* rgb = &palette[colour * 4 + 1];
            pixels[i] = 0xFF000000u | (Uint32(rgb[0]) << 16) | (Uint32(rgb[1]) << 8) | rgb[2];
        }
        return pixels;
    }
    return {};
}

// ---- which window shows what -----------------------------------------------

#ifndef __MORPHOS__
struct Space {
    int width, height, top, bx, bt, bb;
};

Space space() {
    Space s{};
    SDL_OS3_PaneSpace(&s.width, &s.height, &s.top, &s.bx, &s.bt, &s.bb);
    return s;
}

// The map window shows the logical screen without the side column, whose parts
// stand in windows of their own at the right edge of the screen: the small map,
// below it the information, below that the arrows.
void addMapScreen(std::vector<SDL_OS3_Pane>& panes, const Space& s, const char* place) {
    const int n = g_n, sideW = 80 * n, menuH = 8 * n;
    const int smallH = 42 * n, infoH = 150 * n;
    const int sideX = g_logicalW - sideW; // in the picture, not on the screen
    const int side = std::max(0, s.width - sideW - 2 * s.bx);
    SDL_OS3_PaneMinimum(240 * n, 192 * n);
    panes.push_back({Map, Sized, 0, menuH, sideX, g_logicalH - menuH, 0, s.top, "New World"});
    panes.push_back({SmallMap, View, sideX, menuH, sideW, smallH, side, s.top, place});
    const int infoTop = s.top + s.bt + smallH + s.bb;
    panes.push_back({Info, View, sideX, menuH + smallH, sideW, infoH, side, infoTop, "Info"});

    const int arrowsW = std::min(sideW, 39 * n), arrowsH = 30 * n;
    const int underInfo = infoTop + s.bt + infoH + s.bb;
    const int spare = s.height - underInfo - (s.bt + arrowsH + s.bb);
    int x = side + (sideW - arrowsW) / 2, y = underInfo + spare / 3;
    if (spare < 0) { // no room below: over the corner of the map
        x = std::max(0, side - arrowsW - 2 * s.bx);
        y = s.height - arrowsH - s.bt - s.bb;
    }
    panes.push_back({Arrows, Compass, 0, 0, arrowsW, arrowsH, x, y, " "});
}

// The menus of the game as the system's own, on the screen title bar.
void setMenus(const GameMenu* menu) {
    std::vector<SDL_OS3_Menu> entries;
    std::vector<std::string> keys;
    std::string signature;
    if (menu) {
        const auto& sections = menu->getSections();
        keys.reserve(128);
        for (size_t s = 0; s < sections.size(); ++s) {
            entries.push_back({MenuTitle, sections[s].label.c_str(), nullptr, 1, 0});
            signature += sections[s].label + '\n';
            for (size_t i = 0; i < sections[s].items.size() && keys.size() < 120; ++i) {
                const MenuItem& item = sections[s].items[i];
                const char key = item.hotkeys.size() == 1 ? item.hotkeys[0] : 0;
                keys.push_back(key ? std::string(1, static_cast<char>(std::toupper(static_cast<unsigned char>(key))))
                                   : std::string());
                entries.push_back({MenuEntry, item.label.c_str(), keys.back().c_str(), item.enabled ? 1 : 0,
                                   static_cast<int>((s << 8) | i)});
                signature += item.label + (item.enabled ? "+" : "-") + '\n';
            }
        }
    }
    if (signature == g_menus) return;
    g_menus = signature;
    SDL_OS3_SetMenus(entries.empty() ? nullptr : entries.data(), static_cast<int>(entries.size()));
}
#endif

} // namespace

bool amigaStartWindows(bool ownScreen, const std::string& amigaData) {
#ifdef __MORPHOS__
    (void)ownScreen;
    (void)amigaData;
    return false;
#else
    const std::vector<Uint32> backdrop = ownScreen ? loadBackdrop(amigaData) : std::vector<Uint32>{};
    g_windowed = SDL_OS3_StartPanes(ownScreen, backdrop.empty() ? nullptr : backdrop.data(), kBackWidth,
                                    kBackHeight, "Colonization") != 0;
    return g_windowed;
#endif
}

bool amigaWindowed() {
    return g_windowed;
}

void amigaFitWindows(int& width, int& height) {
#ifndef __MORPHOS__
    if (!g_windowed) return;
    const Space s = space();
    int n = std::max(1, std::min(width / 320, height / 200));
    while (n > 1 && (320 * n + 4 * s.bx > s.width || s.top + s.bt + 192 * n + s.bb > s.height)) {
        --n;
    }
    g_n = n;
    width = g_logicalW = 320 * n;
    height = g_logicalH = 200 * n;
    // the map window may be enlarged up to the whole screen
    g_canvasW = std::max(width, s.width + 80 * n);
    g_canvasH = std::max(height, s.height);
    // the map window starts with all the screen the side column leaves
    g_mapW = std::max(240 * n, s.width - 80 * n - 4 * s.bx);
    g_mapH = std::max(192 * n, s.height - s.top - s.bt - std::max(s.bb, s.bt));
#else
    (void)width;
    (void)height;
#endif
}

void amigaWindowCanvas(int& width, int& height, int& scale) {
    width = g_canvasW;
    height = g_canvasH;
    scale = g_n;
}

bool amigaWindowsResized(SDL_Window* window, Screen* screen, bool& recentre) {
    recentre = false;
#ifndef __MORPHOS__
    if (!g_windowed) return false;
    int width = 320 * g_n, height = 200 * g_n; // every screen but the map
    if (auto* game = dynamic_cast<GameScreen*>(screen)) {
        int mapW = 0, mapH = 0;
        recentre = !game->isMapFitted();
        if (SDL_OS3_PaneSize(Map, &mapW, &mapH) && (mapW != g_mapW || mapH != g_mapH)) {
            g_mapW = mapW;
            g_mapH = mapH;
            recentre = true;
        }
        width = std::min(g_canvasW, std::max(width, g_mapW + 80 * g_n));
        height = std::min(g_canvasH, std::max(height, g_mapH + 8 * g_n));
    }
    if (width == g_logicalW && height == g_logicalH) return recentre;
    g_logicalW = width;
    g_logicalH = height;
    amigaSetLogicalSize(window, width, height, g_n);
    return true;
#else
    (void)window;
    (void)screen;
    return false;
#endif
}

int amigaMenuPick(const SDL_Event& event) {
    if (!g_windowed || event.type != SDL_USEREVENT || event.user.data1 != kMenuEvent) {
        return -1;
    }
    return event.user.code;
}

void amigaBeginPopups() {
    g_popups.clear();
}

void amigaPopup(SDL_Renderer* renderer, const SDL_Rect& rect, bool framed) {
    if (g_windowed) {
        g_popups.push_back({amigaToWindow(renderer, rect), framed});
    }
}

void amigaArrangeWindows(SDL_Window* window, Screen* screen) {
#ifndef __MORPHOS__
    if (!g_windowed) return;
    const Space s = space();
    std::vector<SDL_OS3_Pane> panes;
    char place[32] = "Map";
    auto* game = dynamic_cast<GameScreen*>(screen);

    setMenus(game ? &game->getMenu() : nullptr);
    SDL_OS3_SetScreenTitle(game ? game->getStatusMessage().c_str() : nullptr);
    if (game) {
        const SDL_Point tile = game->getFocusTile();
        if (tile.x >= 0 && tile.y >= 0) std::snprintf(place, sizeof place, "%d, %d", tile.x, tile.y);
        addMapScreen(panes, s, place);
        const SDL_Rect whole{0, 0, g_logicalW, g_logicalH};
        for (size_t i = 0; i < g_popups.size() && i < 4; ++i) {
            SDL_Rect r;
            if (!SDL_IntersectRect(&g_popups[i].rect, &whole, &r)) continue;
            panes.push_back({FirstPopup + static_cast<int>(i), Popup, r.x, r.y, r.w, r.h, -1, -1,
                             g_popups[i].framed ? "Colonization" : nullptr});
        }
    } else {
        const bool full = screen && screen->isResponsiveFullWindow();
        const int width = full ? g_logicalW : 320 * g_n, height = full ? g_logicalH : 200 * g_n;
        panes.push_back({Whole, View, 0, 0, width, height, std::max(0, (s.width - width - 2 * s.bx) / 2),
                         std::max(s.top, s.top + (s.height - s.top - height - s.bt - s.bb) / 2), "Colonization"});
    }

    std::string layout;
    for (const SDL_OS3_Pane& p : panes) {
        for (const int value : {p.id, p.x, p.y, p.w, p.h}) layout += std::to_string(value) + ',';
        layout += p.title ? p.title : "";
        layout += ';';
    }
    if (layout == g_layout) return;
    g_layout = layout;
    SDL_OS3_SetPanes(window, panes.data(), static_cast<int>(panes.size()));
    amigaInvalidateUpscaled(); // new windows, or a dialog gone: paint everything
#else
    (void)window;
    (void)screen;
#endif
}

} // namespace Viceroy

#endif
