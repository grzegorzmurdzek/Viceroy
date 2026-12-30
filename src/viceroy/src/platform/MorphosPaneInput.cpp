// Mouse and keyboard of the MorphOS pane windows, as SDL events (after the
// event pump of our AmigaOS 3 SDL driver).
#ifdef __MORPHOS__

#include "platform_amiga_panes.h"
#include "platform_morphos_panes.h"

#include <devices/inputevent.h>
#include <intuition/intuition.h>

#include <proto/exec.h>
#include <proto/intuition.h>
#include <proto/keymap.h>

#include <cstdlib>

namespace Viceroy {
namespace {

constexpr UWORD kWheelUp = 0x7A, kWheelDown = 0x7B; // NewMouse raw keys
constexpr UWORD kRawKeys = 0x78;                    // entries of the table
constexpr int kDoubleClickReach = 4;                // picture pixels

const SDL_Scancode kScancodes[kRawKeys] = {

    /* 0x00 */ SDL_SCANCODE_GRAVE,       /* ` ~ */
    /* 0x01 */ SDL_SCANCODE_1,
    /* 0x02 */ SDL_SCANCODE_2,
    /* 0x03 */ SDL_SCANCODE_3,
    /* 0x04 */ SDL_SCANCODE_4,
    /* 0x05 */ SDL_SCANCODE_5,
    /* 0x06 */ SDL_SCANCODE_6,
    /* 0x07 */ SDL_SCANCODE_7,
    /* 0x08 */ SDL_SCANCODE_8,
    /* 0x09 */ SDL_SCANCODE_9,
    /* 0x0A */ SDL_SCANCODE_0,
    /* 0x0B */ SDL_SCANCODE_MINUS,
    /* 0x0C */ SDL_SCANCODE_EQUALS,
    /* 0x0D */ SDL_SCANCODE_BACKSLASH,   /* international key left of backspace */
    /* 0x0E */ SDL_SCANCODE_UNKNOWN,     /* (undefined) */
    /* 0x0F */ SDL_SCANCODE_KP_0,

    /* 0x10 */ SDL_SCANCODE_Q,
    /* 0x11 */ SDL_SCANCODE_W,
    /* 0x12 */ SDL_SCANCODE_E,
    /* 0x13 */ SDL_SCANCODE_R,
    /* 0x14 */ SDL_SCANCODE_T,
    /* 0x15 */ SDL_SCANCODE_Y,
    /* 0x16 */ SDL_SCANCODE_U,
    /* 0x17 */ SDL_SCANCODE_I,
    /* 0x18 */ SDL_SCANCODE_O,
    /* 0x19 */ SDL_SCANCODE_P,
    /* 0x1A */ SDL_SCANCODE_LEFTBRACKET,
    /* 0x1B */ SDL_SCANCODE_RIGHTBRACKET,
    /* 0x1C */ SDL_SCANCODE_UNKNOWN,     /* (undefined) */
    /* 0x1D */ SDL_SCANCODE_KP_1,
    /* 0x1E */ SDL_SCANCODE_KP_2,
    /* 0x1F */ SDL_SCANCODE_KP_3,

    /* 0x20 */ SDL_SCANCODE_A,
    /* 0x21 */ SDL_SCANCODE_S,
    /* 0x22 */ SDL_SCANCODE_D,
    /* 0x23 */ SDL_SCANCODE_F,
    /* 0x24 */ SDL_SCANCODE_G,
    /* 0x25 */ SDL_SCANCODE_H,
    /* 0x26 */ SDL_SCANCODE_J,
    /* 0x27 */ SDL_SCANCODE_K,
    /* 0x28 */ SDL_SCANCODE_L,
    /* 0x29 */ SDL_SCANCODE_SEMICOLON,
    /* 0x2A */ SDL_SCANCODE_APOSTROPHE,
    /* 0x2B */ SDL_SCANCODE_UNKNOWN,     /* international (#~ on UK) */
    /* 0x2C */ SDL_SCANCODE_UNKNOWN,     /* (undefined) */
    /* 0x2D */ SDL_SCANCODE_KP_4,
    /* 0x2E */ SDL_SCANCODE_KP_5,
    /* 0x2F */ SDL_SCANCODE_KP_6,

    /* 0x30 */ SDL_SCANCODE_UNKNOWN,     /* international (</> on DE) */
    /* 0x31 */ SDL_SCANCODE_Z,
    /* 0x32 */ SDL_SCANCODE_X,
    /* 0x33 */ SDL_SCANCODE_C,
    /* 0x34 */ SDL_SCANCODE_V,
    /* 0x35 */ SDL_SCANCODE_B,
    /* 0x36 */ SDL_SCANCODE_N,
    /* 0x37 */ SDL_SCANCODE_M,
    /* 0x38 */ SDL_SCANCODE_COMMA,
    /* 0x39 */ SDL_SCANCODE_PERIOD,
    /* 0x3A */ SDL_SCANCODE_SLASH,
    /* 0x3B */ SDL_SCANCODE_UNKNOWN,     /* (undefined) */
    /* 0x3C */ SDL_SCANCODE_KP_DECIMAL,
    /* 0x3D */ SDL_SCANCODE_KP_7,
    /* 0x3E */ SDL_SCANCODE_KP_8,
    /* 0x3F */ SDL_SCANCODE_KP_9,

    /* 0x40 */ SDL_SCANCODE_SPACE,
    /* 0x41 */ SDL_SCANCODE_BACKSPACE,
    /* 0x42 */ SDL_SCANCODE_TAB,
    /* 0x43 */ SDL_SCANCODE_KP_ENTER,
    /* 0x44 */ SDL_SCANCODE_RETURN,
    /* 0x45 */ SDL_SCANCODE_ESCAPE,
    /* 0x46 */ SDL_SCANCODE_DELETE,
    /* 0x47 */ SDL_SCANCODE_INSERT,
    /* 0x48 */ SDL_SCANCODE_PAGEUP,
    /* 0x49 */ SDL_SCANCODE_PAGEDOWN,
    /* 0x4A */ SDL_SCANCODE_KP_MINUS,
    /* 0x4B */ SDL_SCANCODE_F11,
    /* 0x4C */ SDL_SCANCODE_UP,
    /* 0x4D */ SDL_SCANCODE_DOWN,
    /* 0x4E */ SDL_SCANCODE_RIGHT,
    /* 0x4F */ SDL_SCANCODE_LEFT,

    /* 0x50 */ SDL_SCANCODE_F1,
    /* 0x51 */ SDL_SCANCODE_F2,
    /* 0x52 */ SDL_SCANCODE_F3,
    /* 0x53 */ SDL_SCANCODE_F4,
    /* 0x54 */ SDL_SCANCODE_F5,
    /* 0x55 */ SDL_SCANCODE_F6,
    /* 0x56 */ SDL_SCANCODE_F7,
    /* 0x57 */ SDL_SCANCODE_F8,
    /* 0x58 */ SDL_SCANCODE_F9,
    /* 0x59 */ SDL_SCANCODE_F10,
    /* 0x5A */ SDL_SCANCODE_UNKNOWN,     /* (undefined) */
    /* 0x5B */ SDL_SCANCODE_UNKNOWN,     /* (undefined) */
    /* 0x5C */ SDL_SCANCODE_KP_DIVIDE,
    /* 0x5D */ SDL_SCANCODE_KP_MULTIPLY,
    /* 0x5E */ SDL_SCANCODE_KP_PLUS,
    /* 0x5F */ SDL_SCANCODE_HELP,        /* Amiga Help key */

    /* 0x60 */ SDL_SCANCODE_LSHIFT,
    /* 0x61 */ SDL_SCANCODE_RSHIFT,
    /* 0x62 */ SDL_SCANCODE_CAPSLOCK,
    /* 0x63 */ SDL_SCANCODE_LCTRL,
    /* 0x64 */ SDL_SCANCODE_LGUI,        /* Left Amiga key */
    /* 0x65 */ SDL_SCANCODE_RGUI,        /* Right Amiga key */
    /* 0x66 */ SDL_SCANCODE_LALT,
    /* 0x67 */ SDL_SCANCODE_RALT,
    /* 0x68 */ SDL_SCANCODE_UNKNOWN,     /* (undefined) */
    /* 0x69 */ SDL_SCANCODE_UNKNOWN,     /* (undefined) */
    /* 0x6A */ SDL_SCANCODE_UNKNOWN,     /* (undefined) */
    /* 0x6B */ SDL_SCANCODE_UNKNOWN,     /* (undefined) */
    /* 0x6C */ SDL_SCANCODE_UNKNOWN,     /* (undefined) */
    /* 0x6D */ SDL_SCANCODE_UNKNOWN,     /* (undefined) */
    /* 0x6E */ SDL_SCANCODE_UNKNOWN,     /* (undefined) */
    /* 0x6F */ SDL_SCANCODE_F12,

    /* 0x70 */ SDL_SCANCODE_HOME,
    /* 0x71 */ SDL_SCANCODE_END,
    /* 0x72 */ SDL_SCANCODE_UNKNOWN,
    /* 0x73 */ SDL_SCANCODE_UNKNOWN,
    /* 0x74 */ SDL_SCANCODE_UNKNOWN,
    /* 0x75 */ SDL_SCANCODE_UNKNOWN,
    /* 0x76 */ SDL_SCANCODE_UNKNOWN,
    /* 0x77 */ SDL_SCANCODE_UNKNOWN,
};

// the keys a click on the compass stands for, row by row
const SDL_Scancode kCompassKeys[9] = {
    SDL_SCANCODE_KP_7, SDL_SCANCODE_KP_8, SDL_SCANCODE_KP_9,
    SDL_SCANCODE_KP_4, SDL_SCANCODE_KP_5, SDL_SCANCODE_KP_6,
    SDL_SCANCODE_KP_1, SDL_SCANCODE_KP_2, SDL_SCANCODE_KP_3};

struct Click {
    ULONG seconds, micros;
    int x, y;
    Uint8 button, count;
};

int g_x = 0, g_y = 0;  // the pointer, in picture pixels
Uint32 g_buttons = 0;  // SDL_BUTTON masks held
Click g_click{};
bool g_pointerShown = true;

Uint16 modifiers(UWORD qualifier) {
    static const struct { UWORD qualifier; Uint16 mod; } kMap[] = {
        {IEQUALIFIER_LSHIFT, KMOD_LSHIFT}, {IEQUALIFIER_RSHIFT, KMOD_RSHIFT},
        {IEQUALIFIER_CAPSLOCK, KMOD_CAPS}, {IEQUALIFIER_CONTROL, KMOD_LCTRL},
        {IEQUALIFIER_LALT, KMOD_LALT},     {IEQUALIFIER_RALT, KMOD_RALT},
        {IEQUALIFIER_LCOMMAND, KMOD_LGUI}, {IEQUALIFIER_RCOMMAND, KMOD_RGUI}};
    Uint16 mods = 0;
    for (const auto& entry : kMap) {
        if (qualifier & entry.qualifier) mods |= entry.mod;
    }
    return mods;
}

void pushKey(SDL_Scancode scancode, bool down, UWORD qualifier) {
    SDL_Event event;
    SDL_zero(event);
    event.type = down ? SDL_KEYDOWN : SDL_KEYUP;
    event.key.state = down ? SDL_PRESSED : SDL_RELEASED;
    event.key.repeat = (qualifier & IEQUALIFIER_REPEAT) ? 1 : 0;
    event.key.keysym.scancode = scancode;
    event.key.keysym.sym = SDL_GetKeyFromScancode(scancode);
    event.key.keysym.mod = modifiers(qualifier);
    SDL_SetModState(static_cast<SDL_Keymod>(event.key.keysym.mod));
    SDL_PushEvent(&event);
}

// SDL reports typed characters apart from keys, and only the Amiga keymap
// knows them. deadkeys is what the message's IAddress points to.
void pushText(UWORD code, UWORD qualifier, APTR deadkeys) {
    const UWORD commands = IEQUALIFIER_LCOMMAND | IEQUALIFIER_RCOMMAND | IEQUALIFIER_CONTROL;
    if (!SDL_IsTextInputActive() || (code & IECODE_UP_PREFIX) || (qualifier & commands)) return;
    struct InputEvent ie;
    SDL_memset(&ie, 0, sizeof ie);
    ie.ie_Class = IECLASS_RAWKEY;
    ie.ie_Code = code;
    ie.ie_Qualifier = qualifier;
    ie.ie_EventAddress = deadkeys;
    char typed[8];
    const LONG length = MapRawKey(&ie, typed, sizeof typed, nullptr);
    const unsigned char c = static_cast<unsigned char>(typed[0]);
    // cursor and function keys give longer control sequences
    if (length != 1 || c < 32 || (c >= 127 && c < 160)) return;
    SDL_Event event;
    SDL_zero(event);
    event.type = SDL_TEXTINPUT;
    // the Amiga character set is Latin-1, SDL wants UTF-8
    if (c < 128) {
        event.text.text[0] = static_cast<char>(c);
    } else {
        event.text.text[0] = static_cast<char>(0xC0 | (c >> 6));
        event.text.text[1] = static_cast<char>(0x80 | (c & 0x3F));
    }
    SDL_PushEvent(&event);
}

void pushWheel(int step) {
    SDL_Event event;
    SDL_zero(event);
    event.type = SDL_MOUSEWHEEL;
    event.wheel.y = step;
    event.wheel.preciseY = static_cast<float>(step);
    event.wheel.mouseX = g_x;
    event.wheel.mouseY = g_y;
    SDL_PushEvent(&event);
}

void rawKey(const struct IntuiMessage& msg, APTR deadkeys) {
    const bool down = !(msg.Code & IECODE_UP_PREFIX);
    const UWORD raw = msg.Code & ~IECODE_UP_PREFIX;
    if (raw == kWheelUp || raw == kWheelDown) {
        if (down) pushWheel(raw == kWheelUp ? 1 : -1); // one press per notch
        return;
    }
    if (raw < kRawKeys && kScancodes[raw] != SDL_SCANCODE_UNKNOWN) {
        pushKey(kScancodes[raw], down, msg.Qualifier);
    }
    pushText(msg.Code, msg.Qualifier, deadkeys);
}

void pushMotion(int x, int y) {
    if (x == g_x && y == g_y) return;
    SDL_Event event;
    SDL_zero(event);
    event.type = SDL_MOUSEMOTION;
    event.motion.state = g_buttons;
    event.motion.x = x;
    event.motion.y = y;
    event.motion.xrel = x - g_x;
    event.motion.yrel = y - g_y;
    g_x = x;
    g_y = y;
    SDL_PushEvent(&event);
}

// how many clicks in a row this press makes
Uint8 countClick(Uint8 button, const struct IntuiMessage& msg) {
    const bool again = button == g_click.button && std::abs(g_x - g_click.x) <= kDoubleClickReach &&
                       std::abs(g_y - g_click.y) <= kDoubleClickReach &&
                       DoubleClick(g_click.seconds, g_click.micros, msg.Seconds, msg.Micros);
    g_click = {msg.Seconds, msg.Micros, g_x, g_y, button, static_cast<Uint8>(again ? g_click.count + 1 : 1)};
    return g_click.count;
}

void mouseButton(const struct IntuiMessage& msg) {
    const bool down = !(msg.Code & IECODE_UP_PREFIX);
    Uint8 button = 0;
    switch (msg.Code & ~IECODE_UP_PREFIX) {
    case IECODE_LBUTTON: button = SDL_BUTTON_LEFT; break;
    case IECODE_RBUTTON: button = SDL_BUTTON_RIGHT; break;
    case IECODE_MBUTTON: button = SDL_BUTTON_MIDDLE; break;
    default: return;
    }
    if (down) g_buttons |= SDL_BUTTON(button);
    else g_buttons &= ~SDL_BUTTON(button);
    SDL_Event event;
    SDL_zero(event);
    event.type = down ? SDL_MOUSEBUTTONDOWN : SDL_MOUSEBUTTONUP;
    event.button.button = button;
    event.button.state = down ? SDL_PRESSED : SDL_RELEASED;
    event.button.clicks = down ? countClick(button, msg) : g_click.count;
    event.button.x = g_x;
    event.button.y = g_y;
    SDL_PushEvent(&event);
}

void paneMouse(struct Window* from, const struct IntuiMessage& msg) {
    const bool buttons = msg.Class == IDCMP_MOUSEBUTTONS;
    int x = 0, y = 0;
    const int kind = morphos::panePoint(from, msg.MouseX, msg.MouseY, &x, &y);
    // let go of an arrow button wherever the button comes up
    if ((buttons && msg.Code == (IECODE_LBUTTON | IECODE_UP_PREFIX)) ||
        (!buttons && !(msg.Qualifier & IEQUALIFIER_LEFTBUTTON))) {
        morphos::compassPress(-1);
    }
    if (kind == SDL_OS3_PANE_COMPASS) {
        if (buttons && msg.Code == IECODE_LBUTTON) {
            morphos::compassPress(y * 3 + x); // seen before the move is made
            pushKey(kCompassKeys[y * 3 + x], true, 0);
            pushKey(kCompassKeys[y * 3 + x], false, 0);
        }
    } else if (kind >= 0) {
        pushMotion(x, y);
        if (buttons) mouseButton(msg);
    } else if (buttons && (msg.Code & IECODE_UP_PREFIX)) {
        mouseButton(msg); // never leave one stuck
    }
    const UWORD held = IEQUALIFIER_LEFTBUTTON | IEQUALIFIER_RBUTTON | IEQUALIFIER_MIDBUTTON;
    if (!(msg.Qualifier & held)) {
        morphos::rightButton(kind == SDL_OS3_PANE_SIZED);
        morphos::paneRelease();
    }
}

void handle(struct Window* win, const struct IntuiMessage& msg, APTR deadkeys) {
    switch (msg.Class) {
    case IDCMP_NEWSIZE: {
        SDL_Event event;
        SDL_zero(event);
        event.type = SDL_WINDOWEVENT;
        event.window.event = SDL_WINDOWEVENT_EXPOSED;
        SDL_PushEvent(&event);
        break;
    }
    case IDCMP_ACTIVEWINDOW:
    case IDCMP_INACTIVEWINDOW:
        if (msg.Class == IDCMP_INACTIVEWINDOW) morphos::compassPress(-1);
        RefreshWindowFrame(win); // MorphOS leaves parts of the title bar as they were
        break;
    case IDCMP_MENUPICK: morphos::menuPick(msg.Code); break;
    case IDCMP_RAWKEY: rawKey(msg, deadkeys); break;
    case IDCMP_MOUSEMOVE:
    case IDCMP_MOUSEBUTTONS: paneMouse(win, msg); break;
    default: break;
    }
}

} // namespace

void amigaPanesPump() {
    for (int i = 0; i < morphos::windowSlots(); ++i) {
        struct Window* win = morphos::window(i);
        struct IntuiMessage* message;
        while (win && (message = reinterpret_cast<struct IntuiMessage*>(GetMsg(win->UserPort)))) {
            const struct IntuiMessage msg = *message;
            const APTR deadkeys = (msg.Class == IDCMP_RAWKEY && msg.IAddress)
                                      ? *static_cast<APTR*>(msg.IAddress) : nullptr;
            ReplyMsg(reinterpret_cast<struct Message*>(message));
            handle(win, msg, deadkeys);
        }
    }
}

void amigaPanesMouse(int* x, int* y) {
    *x = g_x;
    *y = g_y;
}

// The game draws its own pointer while a unit is dragged.
void amigaPanesPointer(bool shown) {
    static UWORD blank[6] = {0, 0, 0, 0, 0, 0};
    if (shown == g_pointerShown) return;
    g_pointerShown = shown;
    for (int i = 0; i < morphos::windowSlots(); ++i) {
        struct Window* win = morphos::window(i);
        if (!win) continue;
        if (shown) ClearPointer(win);
        else SetPointer(win, blank, 1, 16, 0, 0);
    }
}

} // namespace Viceroy

#endif
