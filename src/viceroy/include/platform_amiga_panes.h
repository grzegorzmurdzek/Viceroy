#pragma once

#include <SDL.h>

// One picture shown as several Intuition windows, each with a part of it, on
// the Workbench or on an own screen. AmigaOS 3: our SDL driver does this
// (SDL_os3panes.h there, keep the two in step). MorphOS has the system's SDL,
// so there the game does it itself (MorphosPanes.cpp, MorphosPaneInput.cpp).
extern "C" {

#define SDL_OS3_PANE_VIEW    0 /* a part of the picture */
#define SDL_OS3_PANE_POPUP   1 /* lies over the views, which keep what was there */
#define SDL_OS3_PANE_COMPASS 2 /* eight arrows and a centre, drawn by the layer */
#define SDL_OS3_PANE_SIZED   3 /* a view the user may enlarge */
#define SDL_OS3_PANE_TALL    4 /* a view the user may make taller or lower */

typedef struct SDL_OS3_Pane {
    int id;            /* the window stays open while id, size and kind stay */
    int kind;
    int x, y, w, h;    /* part of the picture; compass: the size only */
    int left, top;     /* where the window first opens; -1: over its view */
    const char* title; /* NULL: no border */
} SDL_OS3_Pane;

#define SDL_OS3_MENU_TITLE     0
#define SDL_OS3_MENU_ITEM      1
#define SDL_OS3_MENU_SEPARATOR 2

typedef struct SDL_OS3_Menu {
    int kind;
    const char* label;
    const char* key; /* the program's own key, shown at the right; or NULL */
    int enabled;
    int code;        /* sent back as SDL_USEREVENT code when picked */
} SDL_OS3_Menu;

/* data1 of the SDL_USEREVENT a picked menu item sends */
#define SDL_OS3_MENU_EVENT ((void*)0x4D454E55)

int SDL_OS3_StartPanes(int own_screen, const Uint32* backdrop, int backdrop_w, int backdrop_h, const char* title);
void SDL_OS3_PaneSpace(int* width, int* height, int* top, int* border_x, int* border_top, int* border_bottom);
void SDL_OS3_SetPanes(SDL_Window* window, const SDL_OS3_Pane* panes, int count);
int SDL_OS3_PaneSize(int id, int* width, int* height);
void SDL_OS3_PaneMinimum(int width, int height);
void SDL_OS3_SetScreenTitle(const char* title);
void SDL_OS3_SetMenus(const SDL_OS3_Menu* entries, int count);

} // extern "C"

#ifdef __MORPHOS__
namespace Viceroy {

// The picture the windows show parts of, made once at the largest size.
bool amigaPanesPicture(int width, int height);
SDL_Surface* amigaPanesSurface();
void amigaPanesShow(const SDL_Rect* rects, int count);
// Turns what the windows have received into SDL events; once per frame.
void amigaPanesPump();
// Where the pointer last was, in picture pixels.
void amigaPanesMouse(int* x, int* y);
void amigaPanesPointer(bool shown);

} // namespace Viceroy
#endif
