#pragma once

#include <SDL.h>

namespace Viceroy {

// Sleeps about as long as asked. SDL_Delay of the AmigaOS 3.x port counts in
// 20 ms ticks, so a pause of 5 ms took about 30 and dominated slow frames.
void amigaSleep(Uint32 ms);

} // namespace Viceroy
