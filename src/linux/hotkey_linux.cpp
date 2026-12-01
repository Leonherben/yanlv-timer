#include "src/linux/hotkey_linux.h"

#include <gtk/gtk.h>

#ifdef YANLV_HAS_X11
#include <gdk/gdkx.h>
#include <X11/Xlib.h>
#include <X11/keysym.h>
#endif

namespace yanlv {
namespace linux_ui {

namespace {
#ifdef YANLV_HAS_X11
constexpr unsigned int kLockMasks[] = {
    0,
    Mod2Mask,
    LockMask,
    Mod2Mask | LockMask
};

GdkFilterReturn OnGdkEventFilter(GdkXEvent* xevent, GdkEvent* /*event*/, gpointer userData) {
    auto* xev = static_cast<XEvent*>(xevent);
    if (!xev || xev->type != KeyPress) {
        return GDK_FILTER_CONTINUE;
    }

    auto* listener = static_cast<HotkeyListenerLinux*>(userData);
    if (listener && listener->HandleX11KeyPress(xev->xkey.keycode, xev->xkey.state)) {
        return GDK_FILTER_REMOVE;
    }
    return GDK_FILTER_CONTINUE;
}
#endif
} // namespace

HotkeyListenerLinux& HotkeyListenerLinux::Instance() {
    static HotkeyListenerLinux instance;
    return instance;
}

HotkeyListenerLinux::~HotkeyListenerLinux() {
    Shutdown();
}

void HotkeyListenerLinux::Initialize(std::function<void()> onToggleClock,
                                     std::function<void()> onTogglePause) {
    Shutdown();
    m_onToggleClock = std::move(onToggleClock);
    m_onTogglePause = std::move(onTogglePause);

#ifdef YANLV_HAS_X11
    GdkDisplay* display = gdk_display_get_default();
    if (!display || !GDK_IS_X11_DISPLAY(display)) {
        return;
    }

    GdkWindow* rootGdk = gdk_get_default_root_window();
    if (!rootGdk) return;

    Display* xdisplay = GDK_DISPLAY_XDISPLAY(display);
    Window root = GDK_WINDOW_XID(rootGdk);
    if (!xdisplay || !root) return;

    KeyCode codeY = XKeysymToKeycode(xdisplay, XK_y);
    KeyCode codeP = XKeysymToKeycode(xdisplay, XK_p);
    if (codeY == 0 && codeP == 0) return;

    m_keycodeY = static_cast<unsigned int>(codeY);
    m_keycodeP = static_cast<unsigned int>(codeP);
    m_rootWindow = static_cast<unsigned long>(root);

    gdk_x11_display_error_trap_push(display);
    for (unsigned int lockMask : kLockMasks) {
        unsigned int mods = ControlMask | Mod1Mask | lockMask;
        if (codeY != 0) {
            XGrabKey(xdisplay, codeY, mods, root, True, GrabModeAsync, GrabModeAsync);
        }
        if (codeP != 0) {
            XGrabKey(xdisplay, codeP, mods, root, True, GrabModeAsync, GrabModeAsync);
        }
    }
    XSync(xdisplay, False);
    gdk_x11_display_error_trap_pop_ignored(display);

    gdk_window_add_filter(nullptr, OnGdkEventFilter, this);
    m_active = true;
#endif
}

bool HotkeyListenerLinux::HandleX11KeyPress(unsigned int keycode, unsigned int state) {
#ifdef YANLV_HAS_X11
    if (!m_active) return false;
    unsigned int mods = state & (ControlMask | Mod1Mask | ShiftMask | Mod4Mask);
    if (mods != (ControlMask | Mod1Mask)) {
        return false;
    }

    if (m_keycodeY != 0 && keycode == m_keycodeY) {
        if (m_onToggleClock) m_onToggleClock();
        return true;
    }
    if (m_keycodeP != 0 && keycode == m_keycodeP) {
        if (m_onTogglePause) m_onTogglePause();
        return true;
    }
#else
    (void)keycode;
    (void)state;
#endif
    return false;
}

void HotkeyListenerLinux::Shutdown() {
#ifdef YANLV_HAS_X11
    if (!m_active) return;
    m_active = false;

    GdkDisplay* display = gdk_display_get_default();
    if (display && GDK_IS_X11_DISPLAY(display)) {
        GdkWindow* rootGdk = gdk_get_default_root_window();
        if (rootGdk) {
            gdk_window_remove_filter(rootGdk, OnGdkEventFilter, this);
        }
        gdk_window_remove_filter(nullptr, OnGdkEventFilter, this);

        Display* xdisplay = GDK_DISPLAY_XDISPLAY(display);
        Window root = static_cast<Window>(m_rootWindow);
        if (xdisplay && root) {
            gdk_x11_display_error_trap_push(display);
            for (unsigned int lockMask : kLockMasks) {
                unsigned int mods = ControlMask | Mod1Mask | lockMask;
                if (m_keycodeY != 0) {
                    XUngrabKey(xdisplay, static_cast<int>(m_keycodeY), mods, root);
                }
                if (m_keycodeP != 0) {
                    XUngrabKey(xdisplay, static_cast<int>(m_keycodeP), mods, root);
                }
            }
            XSync(xdisplay, False);
            gdk_x11_display_error_trap_pop_ignored(display);
        }
    }
#endif
    m_keycodeY = 0;
    m_keycodeP = 0;
    m_rootWindow = 0;
    m_onToggleClock = nullptr;
    m_onTogglePause = nullptr;
}

} // namespace linux_ui
} // namespace yanlv
