#ifdef __amigaos__

#include "platform_amiga_sleep.h"

#ifndef __MORPHOS__ // its SDL_Delay is precise

#include <devices/timer.h>
#include <proto/exec.h>

#include <cstdlib>

namespace Viceroy {
namespace {

// for the main task only: replies signal the task that created the port
struct MsgPort* g_port = nullptr;
struct timerequest* g_timer = nullptr;

void closeTimer() {
    if (g_timer) {
        CloseDevice(reinterpret_cast<struct IORequest*>(g_timer));
        DeleteIORequest(reinterpret_cast<struct IORequest*>(g_timer));
        g_timer = nullptr;
    }
    if (g_port) {
        DeleteMsgPort(g_port);
        g_port = nullptr;
    }
}

bool openTimer() {
    g_port = CreateMsgPort();
    if (!g_port) return false;
    auto* request = reinterpret_cast<struct timerequest*>(CreateIORequest(g_port, sizeof(struct timerequest)));
    if (request && OpenDevice(reinterpret_cast<CONST_STRPTR>(TIMERNAME), UNIT_MICROHZ,
                              reinterpret_cast<struct IORequest*>(request), 0) != 0) {
        DeleteIORequest(reinterpret_cast<struct IORequest*>(request));
        request = nullptr;
    }
    g_timer = request;
    if (!g_timer) {
        closeTimer();
        return false;
    }
    std::atexit(closeTimer);
    return true;
}

} // namespace

void amigaSleep(Uint32 ms) {
    static const bool opened = openTimer();
    if (!opened || !g_timer) {
        SDL_Delay(ms);
        return;
    }
    g_timer->tr_node.io_Command = TR_ADDREQUEST;
    g_timer->tr_time.tv_secs = ms / 1000;
    g_timer->tr_time.tv_micro = (ms % 1000) * 1000;
    DoIO(reinterpret_cast<struct IORequest*>(g_timer));
}

} // namespace Viceroy

#else

namespace Viceroy {
void amigaSleep(Uint32 ms) {
    SDL_Delay(ms);
}
} // namespace Viceroy

#endif
#endif
