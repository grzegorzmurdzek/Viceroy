#pragma once

#include <SDL.h>
#include <string>

// The game in Intuition windows, as the Amiga original had it: the map, the
// information, the small map and the arrows each in their own window, dialogs
// in windows over the map. On the Workbench or on an own screen, which gets the
// original background when the data of Amiga Colonization is at hand.
namespace Viceroy {

class Screen;

// Call after SDL_Init and before the window is created. False when the screen
// cannot do it (it needs 15 bits or more): run in one window then.
bool amigaStartWindows(bool ownScreen, const std::string& amigaData);
bool amigaWindowed();
// Reduces a window size to a multiple of 320x200 whose windows fit the screen.
void amigaFitWindows(int& width, int& height);
// The size to give the SDL window (the game still lays itself out for the
// fitted size) and the enlargement of the picture.
void amigaWindowCanvas(int& width, int& height, int& scale);
// True when the game has to lay itself out anew, for the screen now shown or
// for another size of the map window; recentre then says to show the unit.
bool amigaWindowsResized(SDL_Window* window, Screen* screen, bool& recentre);
// 0 when not in windows. The height of the map window in pixels of the picture,
// and the lines of the side panel down to the bottom of the information window.
int amigaMapViewHeight();
int amigaPanelLines();
// Where in the picture the middle of the map window is, for dialogs to be laid
// out there; false when not in windows.
bool amigaDialogCentre(int& x, int& y);
// The item picked in the system menu as section * 256 + item, else -1.
int amigaMenuPick(const SDL_Event& event);
// Dialogs report where they were drawn, in the coordinates of the renderer.
void amigaBeginPopups();
void amigaPopup(SDL_Renderer* renderer, const SDL_Rect& rect, bool framed);
// After a frame is drawn and before it is shown; screen may be null.
void amigaArrangeWindows(SDL_Window* window, Screen* screen);

} // namespace Viceroy
