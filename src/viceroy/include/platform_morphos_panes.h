#pragma once

// Between the two halves of the MorphOS window layer: MorphosPanes.cpp owns
// the windows, MorphosPaneInput.cpp reads what they receive.

#include <exec/types.h>

#define MORPHOS_MAX_PANES 12

struct Window;

namespace Viceroy::morphos {

// The pane windows and, last, the backdrop; NULL where there is none.
int windowSlots();
struct Window* window(int slot);
// Kind of the pane under a point of window from, with the position in the
// picture (compass: which of the 3 x 3 buttons), or -1 off the panes. While a
// button is held the pane it went down in gets the movement.
int panePoint(struct Window* from, int mx, int my, int* x, int* y);
void paneRelease();
// Whether the right button is for the game or for the menus.
void rightButton(bool program);
// Draws arrow button 0..8 of the compass as held down; -1: none is.
void compassPress(int cell);
void menuPick(UWORD number);

} // namespace Viceroy::morphos
