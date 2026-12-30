// Amiga windows on MorphOS: the window layer of our AmigaOS 3 SDL driver
// (SDL_os3panes.c), here part of the game because MorphOS uses the system's
// SDL, whose one window is left hidden.
#ifdef __MORPHOS__

#include "platform_amiga_panes.h"
#include "platform_morphos_panes.h"

#include <cybergraphx/cybergraphics.h>
#include <graphics/layers.h>
#include <intuition/intuition.h>
#include <intuition/screens.h>
#include <libraries/gadtools.h>

#include <proto/cybergraphics.h>
#include <proto/exec.h>
#include <proto/gadtools.h>
#include <proto/graphics.h>
#include <proto/intuition.h>
#include <proto/layers.h>

#include <cstdlib>

struct Library* CyberGfxBase = nullptr;
struct Library* LayersBase = nullptr;
struct Library* GadToolsBase = nullptr;

namespace Viceroy {
namespace {

constexpr int kMaxPanes = MORPHOS_MAX_PANES;
constexpr int kMaxMenu = 128;
const char kScreenName[] = "VICEROY";
// Our own greys: on a new screen MorphOS's frame pens are nearly as light as
// its background.
constexpr ULONG kBackground = 0xFF8A8F96, kFace = 0xFFB8BCC2, kShine = 0xFFF4F4F4, kShadow = 0xFF404448,
                kCentre = 0xFF6FA8DC,
                kCentreDown = 0xFF4A82B8, kFaceDown = 0xFF90959D;
constexpr ULONG kPaneIdcmp = IDCMP_RAWKEY | IDCMP_MOUSEBUTTONS | IDCMP_MOUSEMOVE | IDCMP_ACTIVEWINDOW |
                             IDCMP_INACTIVEWINDOW | IDCMP_MENUPICK | IDCMP_NEWSIZE;

struct Pane {
    SDL_OS3_Pane spec;
    char title[64];
    struct Window* win;
    bool painted;
};

struct Place {
    int id, left, top;
};

struct State {
    struct Screen* screen;
    bool ownScreen;
    struct Window* backdrop;
    Pane panes[kMaxPanes];
    int count;
    int minW, minH; // of the sized pane
    Pane* captured;
    bool rightTrapped; // the right button goes to the game
    char title[64];
    Place moved[kMaxPanes]; // where the user has put windows that are closed now
    int movedCount;
    SDL_Surface* picture;
};
State g;

// GadTools keeps pointers to the strings
struct Menus {
    struct Menu* strip;
    APTR visual;
    struct NewMenu items[kMaxMenu + 1];
    char labels[kMaxMenu][48];
    char keys[kMaxMenu][4];
};
Menus g_menus;

char g_screenTitle[128] = "Colonization"; // Intuition keeps the pointer

bool isView(int kind) {
    return kind == SDL_OS3_PANE_VIEW || kind == SDL_OS3_PANE_SIZED || kind == SDL_OS3_PANE_TALL;
}

// ---- menus -------------------------------------------------------------------

// The strip belongs to every window; without one the right button is a plain
// button for the program.
void attachMenus(struct Window* win) {
    if (!win || !g_menus.strip) return;
    SetMenuStrip(win, g_menus.strip);
    Forbid();
    if (!g.rightTrapped) win->Flags &= ~WFLG_RMBTRAP;
    Permit();
}

void detachMenus(struct Window* win) {
    if (!win) return;
    if (win->MenuStrip) ClearMenuStrip(win);
    Forbid();
    win->Flags |= WFLG_RMBTRAP;
    Permit();
}

// popups stay without menus: a dialog wants its answer
bool hasMenus(int slot) {
    return slot >= g.count || g.panes[slot].spec.kind != SDL_OS3_PANE_POPUP;
}

void freeMenus() {
    for (int i = 0; i < morphos::windowSlots(); ++i) detachMenus(morphos::window(i));
    if (g_menus.strip) FreeMenus(g_menus.strip);
    if (g_menus.visual) FreeVisualInfo(g_menus.visual);
    g_menus.strip = nullptr;
    g_menus.visual = nullptr;
}

void fillMenu(const SDL_OS3_Menu* entries, int count) {
    SDL_memset(g_menus.items, 0, sizeof g_menus.items);
    for (int i = 0; i < count; ++i) {
        struct NewMenu& item = g_menus.items[i];
        const SDL_OS3_Menu& entry = entries[i];
        SDL_strlcpy(g_menus.labels[i], entry.label ? entry.label : "", sizeof g_menus.labels[i]);
        item.nm_Type = entry.kind == SDL_OS3_MENU_TITLE ? NM_TITLE : NM_ITEM;
        item.nm_Label = entry.kind == SDL_OS3_MENU_SEPARATOR ? reinterpret_cast<STRPTR>(NM_BARLABEL)
                                                             : reinterpret_cast<STRPTR>(g_menus.labels[i]);
        if (entry.kind != SDL_OS3_MENU_ITEM) continue;
        item.nm_UserData = reinterpret_cast<APTR>(static_cast<IPTR>(entry.code + 1));
        if (entry.key && *entry.key) {
            SDL_strlcpy(g_menus.keys[i], entry.key, sizeof g_menus.keys[i]);
            item.nm_CommKey = reinterpret_cast<STRPTR>(g_menus.keys[i]);
            item.nm_Flags |= NM_COMMANDSTRING;
        }
        if (!entry.enabled) item.nm_Flags |= NM_ITEMDISABLED;
    }
    g_menus.items[count].nm_Type = NM_END;
}

// ---- closing -----------------------------------------------------------------

void closeWindow(struct Window* win) {
    if (!win) return;
    detachMenus(win);
    ClearPointer(win);
    CloseWindow(win); // Intuition frees the port and what waits in it
}

void rememberPlace(const Pane& pane) {
    if (!pane.win || !pane.spec.title || pane.spec.kind == SDL_OS3_PANE_POPUP) return;
    int i = 0;
    while (i < g.movedCount && g.moved[i].id != pane.spec.id) ++i;
    if (i == kMaxPanes) return;
    if (i == g.movedCount) ++g.movedCount;
    g.moved[i] = {pane.spec.id, pane.win->LeftEdge, pane.win->TopEdge};
}

void closeLibraries() {
    if (GadToolsBase) CloseLibrary(GadToolsBase);
    if (LayersBase) CloseLibrary(LayersBase);
    if (CyberGfxBase) CloseLibrary(CyberGfxBase);
    GadToolsBase = LayersBase = CyberGfxBase = nullptr;
}

void stopPanes() {
    freeMenus();
    for (int i = 0; i < g.count; ++i) {
        rememberPlace(g.panes[i]);
        closeWindow(g.panes[i].win);
        g.panes[i].win = nullptr;
    }
    g.count = 0;
    g.captured = nullptr;
    closeWindow(g.backdrop);
    g.backdrop = nullptr;
    if (g.screen) {
        if (g.ownScreen) CloseScreen(g.screen);
        else UnlockPubScreen(nullptr, g.screen);
        g.screen = nullptr;
    }
    closeLibraries();
}

// ---- the screen --------------------------------------------------------------

bool openLibraries() {
    CyberGfxBase = OpenLibrary("cybergraphics.library", 41);
    LayersBase = OpenLibrary("layers.library", 39);
    GadToolsBase = OpenLibrary("gadtools.library", 39);
    return CyberGfxBase && LayersBase && GadToolsBase;
}

// An own screen like the Workbench, in the chosen mode if there is one.
struct Screen* openOwnScreen(struct Screen* wb) {
    ULONG modeid = GetVPModeID(&wb->ViewPort);
    const char* env = SDL_getenv("SDL_OS3_MODEID");
    if (env && *env) {
        const ULONG id = static_cast<ULONG>(SDL_strtoul(env, nullptr, 0));
        if (id && IsCyberModeID(id)) modeid = id;
    }
    const ULONG depth = IsCyberModeID(modeid) ? GetCyberIDAttr(CYBRIDATTR_DEPTH, modeid) : 0;
    if (depth < 15) return nullptr;
    // MorphOS draws window frames on a public screen with shared pens; on a
    // private one they are the colour of the background and cannot be seen.
    static const UWORD defaultPens[] = {static_cast<UWORD>(~0)};
    struct Screen* screen = OpenScreenTags(nullptr, SA_LikeWorkbench, TRUE, SA_DisplayID, modeid,
                                           SA_Depth, depth, SA_Title, reinterpret_cast<IPTR>(g.title),
                                           SA_ShowTitle, TRUE, SA_Pens, reinterpret_cast<IPTR>(defaultPens),
                                           SA_SharePens, TRUE,
                                           SA_PubName, reinterpret_cast<IPTR>(kScreenName), TAG_DONE);
    if (screen) PubScreenStatus(screen, 0);
    return screen;
}

// The picture of the Amiga original is 320x256 pixels for a screen of any size
// now: made anew for this one, whole, in the 4:3 a PAL screen showed it in,
// with the dithering of its 32 colours smoothed away and what is left of the
// screen in its own background colour.
void drawBackdrop(const Uint32* source, int sw, int sh) {
    struct Window* win = g.backdrop;
    const int w = win->Width, h = win->Height;
    Uint32* soft = static_cast<Uint32*>(SDL_malloc(static_cast<size_t>(sw) * sh * sizeof(Uint32)));
    Uint32* line = static_cast<Uint32*>(SDL_malloc(w * sizeof(Uint32)));
    if (!soft || !line) {
        SDL_free(soft);
        SDL_free(line);
        return;
    }

    // 3x3 tent filter, and the middle value of each colour: most is background
    int count[3][256] = {};
    for (int y = 0; y < sh; ++y) {
        for (int x = 0; x < sw; ++x) {
            unsigned r = 0, gr = 0, bl = 0;
            for (int dy = -1; dy <= 1; ++dy) {
                const Uint32* row = source + SDL_clamp(y + dy, 0, sh - 1) * sw;
                for (int dx = -1; dx <= 1; ++dx) {
                    const Uint32 p = row[SDL_clamp(x + dx, 0, sw - 1)];
                    const unsigned weight = (dx ? 1 : 2) * (dy ? 1 : 2);
                    r += ((p >> 16) & 255) * weight;
                    gr += ((p >> 8) & 255) * weight;
                    bl += (p & 255) * weight;
                }
            }
            soft[y * sw + x] = 0xFF000000u | ((r / 16) << 16) | ((gr / 16) << 8) | (bl / 16);
            ++count[0][r / 16];
            ++count[1][gr / 16];
            ++count[2][bl / 16];
        }
    }
    Uint32 plain = 0xFF000000u;
    for (int c = 0; c < 3; ++c) {
        int value = 0;
        for (int seen = count[c][0]; value < 255 && seen <= sw * sh / 2;) seen += count[c][++value];
        plain |= static_cast<Uint32>(value) << (16 - 8 * c);
    }

    // where the picture stands on the screen
    int pw = h * 4 / 3, ph = h;
    if (pw > w) {
        pw = w;
        ph = w * 3 / 4;
    }
    const int left = (w - pw) / 2, top = (h - ph) / 2;
    const int fade = pw / 16; // its edges run out into the background

    // a mix of two colours, at most 256 parts of the second
    const auto mix = [](Uint32 a, Uint32 b, unsigned part) {
        const Uint32 rb = ((a & 0xFF00FFu) * (256 - part) + (b & 0xFF00FFu) * part) >> 8;
        const Uint32 green = ((a & 0x00FF00u) * (256 - part) + (b & 0x00FF00u) * part) >> 8;
        return 0xFF000000u | (rb & 0xFF00FFu) | (green & 0x00FF00u);
    };
    for (int y = 0; y < h; ++y) {
        const int py = y - top;
        for (int x = 0; x < w; ++x) {
            const int px = x - left;
            if (px < 0 || px >= pw || py < 0 || py >= ph) {
                line[x] = plain;
                continue;
            }
            // bilinear, in 1/256 of a source pixel
            const int u = SDL_max(0, ((2 * px + 1) * sw * 128) / pw - 128);
            const int v = SDL_max(0, ((2 * py + 1) * sh * 128) / ph - 128);
            const int x0 = SDL_min(u >> 8, sw - 1), x1 = SDL_min(x0 + 1, sw - 1);
            const int y0 = SDL_min(v >> 8, sh - 1), y1 = SDL_min(y0 + 1, sh - 1);
            const Uint32 upper = mix(soft[y0 * sw + x0], soft[y0 * sw + x1], u & 255);
            const Uint32 lower = mix(soft[y1 * sw + x0], soft[y1 * sw + x1], u & 255);
            Uint32 pixel = mix(upper, lower, v & 255);
            // only the sides that have plain screen next to them fade
            int edge = fade;
            if (left > 0) edge = SDL_min(edge, SDL_min(px, pw - 1 - px));
            if (top > 0) edge = SDL_min(edge, SDL_min(py, ph - 1 - py));
            if (edge < fade) pixel = mix(plain, pixel, static_cast<unsigned>(edge * 256 / fade));
            line[x] = pixel;
        }
        WritePixelArray(line, 0, 0, static_cast<UWORD>(w * 4), win->RPort, 0, static_cast<UWORD>(y),
                        static_cast<UWORD>(w), 1, RECTFMT_ARGB);
    }
    SDL_free(soft);
    SDL_free(line);
}

// Row by row from memory, like the pictures: FillPixelArray left an own screen
// untouched under QEMU's graphics card.
void fill(struct RastPort* rp, int x, int y, int w, int h, ULONG argb) {
    static ULONG line[256];
    for (ULONG& pixel : line) pixel = argb;
    for (int row = y; row < y + h; ++row) {
        for (int at = 0; at < w; at += 256) {
            WritePixelArray(line, 0, 0, sizeof line, rp, static_cast<UWORD>(x + at), static_cast<UWORD>(row),
                            static_cast<UWORD>(SDL_min(w - at, 256)), 1, RECTFMT_ARGB);
        }
    }
}

// Without a picture the screen is a plain grey the windows stand out from.
void openBackdrop(const Uint32* source, int width, int height) {
    const int top = g.screen->BarHeight + 1;
    g.backdrop = OpenWindowTags(nullptr, WA_Left, 0, WA_Top, top, WA_Width, g.screen->Width,
                                WA_Height, g.screen->Height - top,
                                WA_CustomScreen, reinterpret_cast<IPTR>(g.screen),
                                WA_Backdrop, TRUE, WA_Borderless, TRUE, WA_RMBTrap, TRUE,
                                WA_ReportMouse, TRUE, WA_NewLookMenus, TRUE, WA_IDCMP, kPaneIdcmp, TAG_DONE);
    if (!g.backdrop) return;
    if (source) drawBackdrop(source, width, height);
    else fill(g.backdrop->RPort, 0, 0, g.backdrop->Width, g.backdrop->Height, kBackground);
}

// ---- the arrows --------------------------------------------------------------

// The pictures on the buttons, after those of the Amiga original: an angle,
// a corner and the arrow that goes round.
constexpr int kGlyph = 13;

const char* const kGlyphUp[kGlyph] = {
    ".............", ".............", ".............", "......#......",
    ".....###.....", "....#####....", "...###.###...", "..###...###..",
    ".##.......##.", ".............", ".............", ".............",
    "............."};
const char* const kGlyphCorner[kGlyph] = {
    ".............", ".............", "..#########..", "..#######....",
    "..#####......", "..####.......", "..###........", "..###........",
    "..##.........", "..##.........", "..#..........", ".............",
    "............."};
const char* const kGlyphRound[kGlyph] = {
    ".............", "......#......", "......##.....", "....#####....",
    "...##.##.....", "..##..#..##..", "..#.......#..", "..#.......#..",
    "..#.......#..", "..##.....##..", "...##...##...", "....#####....",
    "............."};

// a dot of the picture for the button pointing to dx, dy
bool glyphDot(int dx, int dy, int x, int y) {
    const int back = kGlyph - 1;
    if (dx && dy) return kGlyphCorner[dy < 0 ? y : back - y][dx < 0 ? x : back - x] == '#';
    if (dy) return kGlyphUp[dy < 0 ? y : back - y][x] == '#';
    if (dx) return kGlyphUp[dx < 0 ? x : back - x][y] == '#';
    return kGlyphRound[y][x] == '#';
}

// whole dots where there is room for them, else shrunk to fit
void drawGlyph(struct RastPort* rp, int dx, int dy, int x, int y, int w, int h) {
    int size = (w < h ? w : h) - 4;
    if (size >= kGlyph) size -= size % kGlyph;
    if (size < 1) return;
    const int left = x + (w - size) / 2, top = y + (h - size) / 2;
    for (int j = 0; j < size; ++j) {
        for (int i = 0; i < size; ++i) {
            if (glyphDot(dx, dy, i * kGlyph / size, j * kGlyph / size)) WritePixel(rp, left + i, top + j);
        }
    }
}

void drawButton(struct RastPort* rp, int dx, int dy, int x, int y, int w, int h, bool down) {
    const bool centre = !dx && !dy;
    // held down: the light comes from the other side and the arrow sinks a dot
    fill(rp, x, y, w, h, down ? kShine : kShadow);
    fill(rp, x, y, w - 1, h - 1, down ? kShadow : kShine);
    fill(rp, x + 1, y + 1, w - 2, h - 2,
         centre ? (down ? kCentreDown : kCentre) : (down ? kFaceDown : kFace));
    drawGlyph(rp, dx, dy, x + down, y + down, w, h);
}

int g_compassDown = -1; // the button drawn as held, 0..8

// one of the nine buttons, row by row
void drawCell(struct Window* win, int w, int h, int cell, bool down) {
    struct DrawInfo* info = GetScreenDrawInfo(win->WScreen);
    if (!info) return;
    const int cw = w / 3, ch = h / 3, cx = cell % 3, cy = cell / 3;
    SetAPen(win->RPort, info->dri_Pens[TEXTPEN]); // for the arrow
    drawButton(win->RPort, cx - 1, cy - 1, win->BorderLeft + cx * cw, win->BorderTop + cy * ch, cw, ch, down);
    FreeScreenDrawInfo(win->WScreen, info);
}

// eight direction buttons around the one for "wait"
void drawCompass(struct Window* win, int w, int h) {
    fill(win->RPort, win->BorderLeft, win->BorderTop, w, h, kShadow);
    for (int cell = 0; cell < 9; ++cell) drawCell(win, w, h, cell, false);
    g_compassDown = -1;
}

// ---- opening -----------------------------------------------------------------

int titleBorder() {
    return g.screen->WBorTop + g.screen->Font->ta_YSize + 1;
}

// where a popup goes so that its content covers the same part of a view
void overView(const SDL_OS3_Pane& spec, bool bordered, int& left, int& top) {
    const int mx = spec.x + spec.w / 2, my = spec.y + spec.h / 2;
    left = (g.screen->Width - spec.w) / 2;
    top = (g.screen->Height - spec.h) / 2;
    for (int i = 0; i < g.count; ++i) {
        const Pane& view = g.panes[i];
        const SDL_OS3_Pane& v = view.spec;
        if (!view.win || !isView(v.kind) || mx < v.x || mx >= v.x + v.w || my < v.y || my >= v.y + v.h) continue;
        left = view.win->LeftEdge + view.win->BorderLeft + spec.x - v.x;
        top = view.win->TopEdge + view.win->BorderTop + spec.y - v.y;
        break;
    }
    if (bordered) {
        left -= g.screen->WBorLeft;
        top -= titleBorder();
    }
}

// never smaller than it opens; the zoom gadget gives it the whole screen
void limitSize(struct Window* win) {
    const int w = g.minW + win->BorderLeft + win->BorderRight;
    const int h = g.minH + win->BorderTop + win->BorderBottom;
    WindowLimits(win, SDL_min(w, static_cast<int>(win->Width)), SDL_min(h, static_cast<int>(win->Height)),
                 g.screen->Width, g.screen->Height);
}

// the height only: from square to what the picture has below
void limitHeight(struct Window* win, const SDL_OS3_Pane& spec) {
    const int frame = win->BorderTop + win->BorderBottom;
    WindowLimits(win, win->Width, SDL_min(frame + spec.w, static_cast<int>(win->Height)), win->Width,
                 SDL_max(frame + g.screen->Height - spec.y, static_cast<int>(win->Height)));
}

void placePane(const SDL_OS3_Pane& spec, int& left, int& top) {
    const bool bordered = spec.title != nullptr, popup = spec.kind == SDL_OS3_PANE_POPUP;
    int width = spec.w, height = spec.h;
    if (bordered) {
        width += g.screen->WBorLeft + g.screen->WBorRight;
        height += titleBorder() + g.screen->WBorBottom;
    }
    left = spec.left;
    top = spec.top;
    if (popup && left < 0) overView(spec, bordered, left, top);
    for (int i = 0; !popup && i < g.movedCount; ++i) {
        if (g.moved[i].id == spec.id) {
            left = g.moved[i].left;
            top = g.moved[i].top;
        }
    }
    left = SDL_max(0, SDL_min(left, g.screen->Width - width));
    top = SDL_max(0, SDL_min(top, g.screen->Height - height));
}

void openPane(Pane& pane) {
    const SDL_OS3_Pane& spec = pane.spec;
    const bool bordered = spec.title != nullptr, popup = spec.kind == SDL_OS3_PANE_POPUP;
    const bool sized = spec.kind == SDL_OS3_PANE_SIZED;
    const bool tall = spec.kind == SDL_OS3_PANE_TALL;
    static struct IBox whole; // for the zoom gadget
    int left = 0, top = 0;
    placePane(spec, left, top);
    whole.Left = 0;
    whole.Top = g.screen->BarHeight + 1;
    whole.Width = g.screen->Width;
    whole.Height = g.screen->Height - g.screen->BarHeight - 1;

    pane.win = OpenWindowTags(nullptr,
        WA_Left, left, WA_Top, top, WA_InnerWidth, spec.w, WA_InnerHeight, spec.h,
        g.ownScreen ? WA_CustomScreen : WA_PubScreen, reinterpret_cast<IPTR>(g.screen),
        bordered ? WA_Title : TAG_IGNORE, reinterpret_cast<IPTR>(pane.title),
        WA_DragBar, bordered, WA_DepthGadget, bordered, WA_Borderless, !bordered,
        WA_SmartRefresh, TRUE, WA_RMBTrap, TRUE, WA_ReportMouse, TRUE, WA_NewLookMenus, TRUE,
        WA_ScreenTitle, reinterpret_cast<IPTR>(g_screenTitle),
        sized || tall ? WA_SizeGadget : TAG_IGNORE, TRUE,
        sized || tall ? WA_SizeBBottom : TAG_IGNORE, TRUE,
        sized ? WA_Zoom : TAG_IGNORE, reinterpret_cast<IPTR>(&whole),
        WA_AutoAdjust, TRUE,
        WA_Activate, !popup && spec.kind != SDL_OS3_PANE_COMPASS,
        WA_IDCMP, kPaneIdcmp,
        TAG_DONE);
    pane.painted = false;
    if (!pane.win) return;
    if (sized) limitSize(pane.win);
    if (tall) limitHeight(pane.win, spec);
    if (!popup) attachMenus(pane.win);
    if (spec.kind == SDL_OS3_PANE_COMPASS) drawCompass(pane.win, spec.w, spec.h);
}

// Moves the open window of a pane that stays over to its new description.
void keepWindow(Pane& next, const SDL_OS3_Pane& spec) {
    for (int i = 0; i < g.count; ++i) {
        Pane& old = g.panes[i];
        const bool sameSize = old.spec.w == spec.w && old.spec.h == spec.h;
        const bool samePart = sameSize && old.spec.x == spec.x && old.spec.y == spec.y;
        if (!old.win || old.spec.id != spec.id || old.spec.kind != spec.kind ||
            (old.spec.title != nullptr) != (spec.title != nullptr) ||
            (spec.kind != SDL_OS3_PANE_SIZED && spec.kind != SDL_OS3_PANE_TALL && !sameSize) ||
            (spec.kind == SDL_OS3_PANE_POPUP && !samePart)) {
            continue;
        }
        next.win = old.win;
        next.painted = old.painted && samePart;
        old.win = nullptr;
        return;
    }
}

// ---- showing -----------------------------------------------------------------

// copy a part of the picture to a view, leaving out what popups cover
void blitPart(const Pane& pane, SDL_Rect part, int first) {
    for (int i = first; isView(pane.spec.kind) && pane.painted && i < g.count; ++i) {
        const Pane& over = g.panes[i];
        const SDL_Rect hole{over.spec.x, over.spec.y, over.spec.w, over.spec.h};
        SDL_Rect cross;
        if (!over.win || over.spec.kind != SDL_OS3_PANE_POPUP || !SDL_IntersectRect(&part, &hole, &cross)) {
            continue;
        }
        // above, below, left and right of the hole
        const SDL_Rect pieces[4] = {
            {part.x, part.y, part.w, cross.y - part.y},
            {part.x, cross.y + cross.h, part.w, part.y + part.h - cross.y - cross.h},
            {part.x, cross.y, cross.x - part.x, cross.h},
            {cross.x + cross.w, cross.y, part.x + part.w - cross.x - cross.w, cross.h}};
        for (const SDL_Rect& piece : pieces) {
            if (piece.w > 0 && piece.h > 0) blitPart(pane, piece, i + 1);
        }
        return;
    }
    WritePixelArray(g.picture->pixels, part.x, part.y, g.picture->pitch, pane.win->RPort,
                    pane.win->BorderLeft + part.x - pane.spec.x, pane.win->BorderTop + part.y - pane.spec.y,
                    part.w, part.h, RECTFMT_ARGB);
}

Pane* paneOfLayer(const struct Layer* layer) {
    for (int i = 0; layer && i < g.count; ++i) {
        if (g.panes[i].win && g.panes[i].win->WLayer == layer) return &g.panes[i];
    }
    return nullptr;
}

} // namespace

// ---- for MorphosPaneInput.cpp ------------------------------------------------

namespace morphos {

int windowSlots() {
    return g.count + 1;
}

struct Window* window(int slot) {
    if (slot < 0 || slot > g.count) return nullptr;
    return slot < g.count ? g.panes[slot].win : g.backdrop;
}

int panePoint(struct Window* from, int mx, int my, int* x, int* y) {
    struct Screen* screen = from->WScreen;
    const int sx = from->LeftEdge + mx, sy = from->TopEdge + my;
    Pane* pane = g.captured;
    if (!pane) {
        LockLayerInfo(&screen->LayerInfo);
        pane = paneOfLayer(WhichLayer(&screen->LayerInfo, sx, sy));
        UnlockLayerInfo(&screen->LayerInfo);
    }
    if (!pane) return -1;
    int px = sx - pane->win->LeftEdge - pane->win->BorderLeft;
    int py = sy - pane->win->TopEdge - pane->win->BorderTop;
    if (!g.captured) {
        // a sized pane may be larger than what it shows until the program adapts
        if (px < 0 || py < 0 || px >= pane->spec.w || py >= pane->spec.h) return -1; // the border
        g.captured = pane; // dropped again unless a button is down
    }
    px = SDL_max(0, SDL_min(px, pane->spec.w - 1));
    py = SDL_max(0, SDL_min(py, pane->spec.h - 1));
    const bool compass = pane->spec.kind == SDL_OS3_PANE_COMPASS;
    *x = compass ? px * 3 / pane->spec.w : pane->spec.x + px;
    *y = compass ? py * 3 / pane->spec.h : pane->spec.y + py;
    return pane->spec.kind;
}

void compassPress(int cell) {
    if (cell == g_compassDown) return;
    for (int i = 0; i < g.count; ++i) {
        const Pane& pane = g.panes[i];
        if (!pane.win || pane.spec.kind != SDL_OS3_PANE_COMPASS) continue;
        if (g_compassDown >= 0) drawCell(pane.win, pane.spec.w, pane.spec.h, g_compassDown, false);
        if (cell >= 0) drawCell(pane.win, pane.spec.w, pane.spec.h, cell, true);
    }
    g_compassDown = cell;
}

void paneRelease() {
    g.captured = nullptr;
}

// Over the map the right button belongs to the game, which drags the map with
// it; elsewhere it opens the menus. All windows change at once: MorphOS asks the
// window under the pointer, not the active one.
void rightButton(bool program) {
    g.rightTrapped = program;
    for (int i = 0; i < windowSlots(); ++i) {
        struct Window* win = window(i);
        if (!win || !win->MenuStrip) continue;
        Forbid();
        if (program) win->Flags |= WFLG_RMBTRAP;
        else win->Flags &= ~WFLG_RMBTRAP;
        Permit();
    }
}

void menuPick(UWORD number) {
    while (number != MENUNULL && g_menus.strip) {
        struct MenuItem* item = ItemAddress(g_menus.strip, number);
        if (!item) break;
        if (GTMENUITEM_USERDATA(item)) {
            SDL_Event event;
            SDL_zero(event);
            event.type = SDL_USEREVENT;
            event.user.code = static_cast<Sint32>(reinterpret_cast<IPTR>(GTMENUITEM_USERDATA(item))) - 1;
            event.user.data1 = SDL_OS3_MENU_EVENT;
            SDL_PushEvent(&event);
        }
        number = item->NextSelect;
    }
}

} // namespace morphos

// ---- the picture -------------------------------------------------------------

bool amigaPanesPicture(int width, int height) {
    SDL_FreeSurface(g.picture);
    g.picture = SDL_CreateRGBSurfaceWithFormat(0, width, height, 32, SDL_PIXELFORMAT_ARGB8888);
    return g.picture != nullptr;
}

SDL_Surface* amigaPanesSurface() {
    return g.picture;
}

void amigaPanesShow(const SDL_Rect* rects, int count) {
    if (!g.picture) return;
    const SDL_Rect bounds{0, 0, g.picture->w, g.picture->h};
    for (int i = 0; i < g.count; ++i) {
        const Pane& pane = g.panes[i];
        if (!pane.win || pane.spec.kind == SDL_OS3_PANE_COMPASS) continue;
        // never over the borders, whatever size the window has just become
        const SDL_Rect inner{pane.spec.x, pane.spec.y,
            SDL_min(pane.spec.w, pane.win->Width - pane.win->BorderLeft - pane.win->BorderRight),
            SDL_min(pane.spec.h, pane.win->Height - pane.win->BorderTop - pane.win->BorderBottom)};
        SDL_Rect shown, part;
        if (!SDL_IntersectRect(&inner, &bounds, &shown)) continue;
        for (int r = 0; r < count; ++r) {
            if (SDL_IntersectRect(&shown, &rects[r], &part)) blitPart(pane, part, 0);
        }
    }
    for (int i = 0; i < g.count; ++i) g.panes[i].painted = true;
}

} // namespace Viceroy

// ---- what AmigaWindows.cpp calls ---------------------------------------------

using namespace Viceroy;

extern "C" int SDL_OS3_StartPanes(int own_screen, const Uint32* backdrop, int backdrop_w, int backdrop_h,
                                  const char* title) {
    static bool registered = false;
    stopPanes();
    struct Screen* wb = openLibraries() ? LockPubScreen(nullptr) : nullptr;
    if (!wb) {
        closeLibraries();
        return 0;
    }
    SDL_strlcpy(g.title, title ? title : "SDL", sizeof g.title);
    g.ownScreen = own_screen != 0;
    if (own_screen) {
        g.screen = openOwnScreen(wb);
        UnlockPubScreen(nullptr, wb);
    } else if (GetBitMapAttr(wb->RastPort.BitMap, BMA_DEPTH) >= 15) {
        g.screen = wb; // stays locked until the windows close
    } else {
        UnlockPubScreen(nullptr, wb);
    }
    if (!g.screen) {
        closeLibraries();
        return 0;
    }
    if (!registered) registered = std::atexit(stopPanes) == 0; // however the game ends
    if (own_screen) openBackdrop(backdrop, backdrop_w, backdrop_h);
    return 1;
}

extern "C" void SDL_OS3_PaneSpace(int* width, int* height, int* top, int* border_x, int* border_top,
                                  int* border_bottom) {
    const struct Screen* screen = g.screen;
    *width = screen ? screen->Width : 0;
    *height = screen ? screen->Height : 0;
    *top = screen ? screen->BarHeight + 1 : 0;
    *border_x = screen ? screen->WBorLeft : 0;
    *border_top = screen ? titleBorder() : 0;
    *border_bottom = screen ? screen->WBorBottom : 0;
}

extern "C" void SDL_OS3_SetPanes(SDL_Window*, const SDL_OS3_Pane* panes, int count) {
    if (!g.screen) return;
    if (count > kMaxPanes) count = kMaxPanes;
    static Pane next[kMaxPanes];
    SDL_memset(next, 0, sizeof next);
    // keep the windows that stay, then close the rest, then open the new
    for (int i = 0; i < count; ++i) {
        next[i].spec = panes[i];
        SDL_strlcpy(next[i].title, panes[i].title ? panes[i].title : "", sizeof next[i].title);
        keepWindow(next[i], panes[i]);
    }
    for (int i = 0; i < g.count; ++i) {
        if (!g.panes[i].win) continue;
        rememberPlace(g.panes[i]);
        closeWindow(g.panes[i].win);
    }
    g.captured = nullptr;
    g.count = count;
    SDL_memcpy(g.panes, next, sizeof(Pane) * count);
    bool opened = false;
    for (int i = 0; i < count; ++i) {
        Pane& pane = g.panes[i];
        pane.spec.title = panes[i].title ? pane.title : nullptr;
        if (!pane.win) {
            openPane(pane);
            opened = true;
        } else if (pane.spec.title) {
            // Intuition keeps the pointer: give it the new text
            SetWindowTitles(pane.win, pane.title, reinterpret_cast<STRPTR>(-1));
            RefreshWindowFrame(pane.win); // or MorphOS leaves the bar half in the wrong colour
        }
    }
    for (int i = 0; opened && i < count; ++i) {
        if (g.panes[i].win && g.panes[i].spec.kind == SDL_OS3_PANE_POPUP) WindowToFront(g.panes[i].win);
    }
}

extern "C" int SDL_OS3_PaneSize(int id, int* width, int* height) {
    for (int i = 0; i < g.count; ++i) {
        const struct Window* win = g.panes[i].win;
        if (win && g.panes[i].spec.id == id) {
            *width = win->Width - win->BorderLeft - win->BorderRight;
            *height = win->Height - win->BorderTop - win->BorderBottom;
            return 1;
        }
    }
    return 0;
}

extern "C" void SDL_OS3_PaneMinimum(int width, int height) {
    g.minW = width;
    g.minH = height;
}

extern "C" void SDL_OS3_SetScreenTitle(const char* title) {
    char next[sizeof g_screenTitle];
    SDL_strlcpy(next, title && *title ? title : "Colonization", sizeof next);
    if (!g.screen || SDL_strcmp(next, g_screenTitle) == 0) return;
    SDL_strlcpy(g_screenTitle, next, sizeof g_screenTitle);
    for (int i = 0; i < morphos::windowSlots(); ++i) {
        struct Window* win = morphos::window(i);
        if (!win) continue;
        SetWindowTitles(win, reinterpret_cast<STRPTR>(-1), g_screenTitle);
        RefreshWindowFrame(win);
    }
}

extern "C" void SDL_OS3_SetMenus(const SDL_OS3_Menu* entries, int count) {
    if (!g.screen) return;
    freeMenus();
    if (count <= 0) return;
    if (count > kMaxMenu) count = kMaxMenu;
    fillMenu(entries, count);
    g_menus.visual = GetVisualInfoA(g.screen, nullptr);
    g_menus.strip = g_menus.visual ? CreateMenusA(g_menus.items, nullptr) : nullptr;
    if (!g_menus.strip) return;
    struct TagItem tags[] = {{GTMN_NewLookMenus, TRUE}, {TAG_DONE, 0}};
    if (!LayoutMenusA(g_menus.strip, g_menus.visual, tags)) {
        freeMenus();
        return;
    }
    for (int i = 0; i < morphos::windowSlots(); ++i) {
        if (hasMenus(i)) attachMenus(morphos::window(i));
    }
}

#endif
