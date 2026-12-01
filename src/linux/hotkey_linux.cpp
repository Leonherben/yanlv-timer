#include "src/linux/hotkey_linux.h"
#include "src/utils/platform_utils.h"

#include <gio/gio.h>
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

unsigned int ToX11Mods(const utils::HotkeySpec& spec) {
    unsigned int mods = 0;
    if (spec.ctrl) mods |= ControlMask;
    if (spec.alt) mods |= Mod1Mask;
    if (spec.shift) mods |= ShiftMask;
    if (spec.super) mods |= Mod4Mask;
    return mods;
}

KeySym ToX11KeySym(char key) {
    if (key >= 'A' && key <= 'Z') {
        return static_cast<KeySym>(XK_a + (key - 'A'));
    }
    if (key >= '0' && key <= '9') {
        return static_cast<KeySym>(XK_0 + (key - '0'));
    }
    return NoSymbol;
}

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

std::string ToXdgTriggerDescription(const utils::HotkeySpec& spec) {
    std::string out;
    if (spec.ctrl) out += "CTRL+";
    if (spec.alt) out += "ALT+";
    if (spec.shift) out += "SHIFT+";
    if (spec.super) out += "LOGO+";
    out.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(spec.key))));
    return out;
}

void OnPortalActivated(GDBusConnection* /*conn*/,
                       const gchar* /*senderName*/,
                       const gchar* /*objectPath*/,
                       const gchar* /*interfaceName*/,
                       const gchar* /*signalName*/,
                       GVariant* parameters,
                       gpointer userData) {
    if (!parameters || !userData) return;
    const gchar* sessionHandle = nullptr;
    const gchar* shortcutId = nullptr;
    guint64 timestamp = 0;
    GVariant* options = nullptr;
    g_variant_get(parameters, "(&o&st@a{sv})", &sessionHandle, &shortcutId, &timestamp, &options);
    if (options) g_variant_unref(options);
    if (shortcutId) {
        static_cast<HotkeyListenerLinux*>(userData)->DispatchActivatedShortcut(shortcutId);
    }
}

struct PortalBindContext {
    GDBusConnection* conn = nullptr;
    std::string toggleClockTrigger;
    std::string togglePauseTrigger;
    std::string expectedReqPath;
    std::string* outSessionHandle = nullptr;
};

void OnCreateSessionResponse(GDBusConnection* /*conn*/,
                             const gchar* /*senderName*/,
                             const gchar* objectPath,
                             const gchar* /*interfaceName*/,
                             const gchar* /*signalName*/,
                             GVariant* parameters,
                             gpointer userData) {
    auto* ctx = static_cast<PortalBindContext*>(userData);
    if (!ctx || !parameters || !objectPath) return;
    if (ctx->expectedReqPath != objectPath) return;

    guint32 responseCode = 1;
    GVariant* results = nullptr;
    g_variant_get(parameters, "(u@a{sv})", &responseCode, &results);
    if (responseCode != 0 || !results) {
        if (results) g_variant_unref(results);
        return;
    }

    const gchar* sessionHandle = nullptr;
    if (g_variant_lookup(results, "session_handle", "&s", &sessionHandle) && sessionHandle) {
        if (ctx->outSessionHandle) {
            *ctx->outSessionHandle = sessionHandle;
        }

        GVariantBuilder shortcutsBuilder;
        g_variant_builder_init(&shortcutsBuilder, G_VARIANT_TYPE("a(sa{sv})"));

        auto addShortcut = [&](const char* id, const char* desc, const std::string& trigger) {
            GVariantBuilder opt;
            g_variant_builder_init(&opt, G_VARIANT_TYPE("a{sv}"));
            g_variant_builder_add(&opt, "{sv}", "description", g_variant_new_string(desc));
            if (!trigger.empty()) {
                g_variant_builder_add(&opt, "{sv}", "preferred_trigger", g_variant_new_string(trigger.c_str()));
            }
            g_variant_builder_add(&shortcutsBuilder, "(sa{sv})", id, &opt);
        };

        addShortcut("yanlv-toggle-clock", "显示或隐藏言律悬浮时钟", ctx->toggleClockTrigger);
        addShortcut("yanlv-toggle-pause", "暂停或恢复当前专注", ctx->togglePauseTrigger);

        GVariantBuilder bindOpts;
        g_variant_builder_init(&bindOpts, G_VARIANT_TYPE("a{sv}"));
        g_dbus_connection_call(
            ctx->conn,
            "org.freedesktop.portal.Desktop",
            "/org/freedesktop/portal/desktop",
            "org.freedesktop.portal.GlobalShortcuts",
            "BindShortcuts",
            g_variant_new("(o@a(sa{sv})s@a{sv})",
                          sessionHandle,
                          g_variant_builder_end(&shortcutsBuilder),
                          "",
                          g_variant_builder_end(&bindOpts)),
            nullptr,
            G_DBUS_CALL_FLAGS_NONE,
            3000,
            nullptr,
            nullptr,
            nullptr
        );
    }
    g_variant_unref(results);
}
} // namespace

HotkeyListenerLinux& HotkeyListenerLinux::Instance() {
    static HotkeyListenerLinux instance;
    return instance;
}

HotkeyListenerLinux::~HotkeyListenerLinux() {
    Shutdown();
}

void HotkeyListenerLinux::Initialize(std::function<void()> onToggleClock,
                                     std::function<void()> onTogglePause,
                                     const std::string& toggleClockSpec,
                                     const std::string& togglePauseSpec) {
    Shutdown();
    m_onToggleClock = std::move(onToggleClock);
    m_onTogglePause = std::move(onTogglePause);

    utils::HotkeySpec clockSpec{};
    if (!utils::ParseHotkeySpec(toggleClockSpec, clockSpec)) {
        utils::ParseHotkeySpec("Ctrl+Alt+Y", clockSpec);
    }
    utils::HotkeySpec pauseSpec{};
    if (!utils::ParseHotkeySpec(togglePauseSpec, pauseSpec)) {
        utils::ParseHotkeySpec("Ctrl+Alt+P", pauseSpec);
    }

    GdkDisplay* display = gdk_display_get_default();
    if (!display) {
        return;
    }

#ifdef YANLV_HAS_X11
    if (GDK_IS_X11_DISPLAY(display)) {
        GdkWindow* rootGdk = gdk_get_default_root_window();
        if (!rootGdk) return;

        Display* xdisplay = GDK_DISPLAY_XDISPLAY(display);
        Window root = GDK_WINDOW_XID(rootGdk);
        if (!xdisplay || !root) return;

        KeyCode codeClock = XKeysymToKeycode(xdisplay, ToX11KeySym(clockSpec.key));
        KeyCode codePause = XKeysymToKeycode(xdisplay, ToX11KeySym(pauseSpec.key));
        if (codeClock == 0 && codePause == 0) return;

        m_keycodeClock = static_cast<unsigned int>(codeClock);
        m_keycodePause = static_cast<unsigned int>(codePause);
        m_modsClock = ToX11Mods(clockSpec);
        m_modsPause = ToX11Mods(pauseSpec);
        m_rootWindow = static_cast<unsigned long>(root);

        gdk_x11_display_error_trap_push(display);
        for (unsigned int lockMask : kLockMasks) {
            if (codeClock != 0) {
                XGrabKey(xdisplay, codeClock, m_modsClock | lockMask, root, True, GrabModeAsync, GrabModeAsync);
            }
            if (codePause != 0) {
                XGrabKey(xdisplay, codePause, m_modsPause | lockMask, root, True, GrabModeAsync, GrabModeAsync);
            }
        }
        XSync(xdisplay, False);
        gdk_x11_display_error_trap_pop_ignored(display);

        gdk_window_add_filter(nullptr, OnGdkEventFilter, this);
        m_x11Active = true;
        return;
    }
#endif

    // Non-X11 (Wayland): attempt XDG Desktop Portal GlobalShortcuts cleanly
    if (!TryInitWaylandPortal(ToXdgTriggerDescription(clockSpec), ToXdgTriggerDescription(pauseSpec))) {
        g_message("YanlvTimer: Global hotkeys unavailable on this Wayland compositor; tray/clock shortcuts remain active.");
    }
}

bool HotkeyListenerLinux::TryInitWaylandPortal(const std::string& toggleClockTrigger,
                                               const std::string& togglePauseTrigger) {
    GError* err = nullptr;
    GDBusConnection* conn = g_bus_get_sync(G_BUS_TYPE_SESSION, nullptr, &err);
    if (err || !conn) {
        if (err) g_error_free(err);
        return false;
    }
    m_portalConn = conn;

    m_portalSignalSubId = g_dbus_connection_signal_subscribe(
        conn,
        "org.freedesktop.portal.Desktop",
        "org.freedesktop.portal.GlobalShortcuts",
        "Activated",
        "/org/freedesktop/portal/desktop",
        nullptr,
        G_DBUS_SIGNAL_FLAGS_NONE,
        OnPortalActivated,
        this,
        nullptr
    );

    static unsigned int s_reqSeq = 0;
    ++s_reqSeq;
    std::string token = "yanlv_gs_" + std::to_string(s_reqSeq);
    std::string sessToken = "yanlv_sess_" + std::to_string(s_reqSeq);

    auto* bindCtx = new PortalBindContext{
        conn,
        toggleClockTrigger,
        togglePauseTrigger,
        "",
        &m_portalSessionHandle
    };

    GVariantBuilder opts;
    g_variant_builder_init(&opts, G_VARIANT_TYPE("a{sv}"));
    g_variant_builder_add(&opts, "{sv}", "handle_token", g_variant_new_string(token.c_str()));
    g_variant_builder_add(&opts, "{sv}", "session_handle_token", g_variant_new_string(sessToken.c_str()));

    GVariant* reply = g_dbus_connection_call_sync(
        conn,
        "org.freedesktop.portal.Desktop",
        "/org/freedesktop/portal/desktop",
        "org.freedesktop.portal.GlobalShortcuts",
        "CreateSession",
        g_variant_new("(@a{sv})", g_variant_builder_end(&opts)),
        G_VARIANT_TYPE("(o)"),
        G_DBUS_CALL_FLAGS_NO_AUTO_START,
        1500,
        nullptr,
        &err
    );
    if (err || !reply) {
        if (err) g_error_free(err);
        delete bindCtx;
        ShutdownWaylandPortal();
        return false;
    }

    const gchar* reqPath = nullptr;
    g_variant_get(reply, "(&o)", &reqPath);
    if (reqPath) {
        bindCtx->expectedReqPath = reqPath;
        m_portalRespSubId = g_dbus_connection_signal_subscribe(
            conn,
            "org.freedesktop.portal.Desktop",
            "org.freedesktop.portal.Request",
            "Response",
            reqPath,
            nullptr,
            G_DBUS_SIGNAL_FLAGS_NONE,
            OnCreateSessionResponse,
            bindCtx,
            [](gpointer data) { delete static_cast<PortalBindContext*>(data); }
        );
    } else {
        delete bindCtx;
    }
    g_variant_unref(reply);
    return reqPath != nullptr;
}

void HotkeyListenerLinux::ShutdownWaylandPortal() {
    auto* conn = static_cast<GDBusConnection*>(m_portalConn);
    if (conn) {
        if (m_portalSignalSubId != 0) {
            g_dbus_connection_signal_unsubscribe(conn, m_portalSignalSubId);
            m_portalSignalSubId = 0;
        }
        if (m_portalRespSubId != 0) {
            g_dbus_connection_signal_unsubscribe(conn, m_portalRespSubId);
            m_portalRespSubId = 0;
        }
        if (!m_portalSessionHandle.empty()) {
            g_dbus_connection_call(
                conn,
                "org.freedesktop.portal.Desktop",
                m_portalSessionHandle.c_str(),
                "org.freedesktop.portal.Session",
                "Close",
                nullptr,
                nullptr,
                G_DBUS_CALL_FLAGS_NONE,
                500,
                nullptr,
                nullptr,
                nullptr
            );
            m_portalSessionHandle.clear();
        }
        g_object_unref(conn);
        m_portalConn = nullptr;
    }
}

void HotkeyListenerLinux::DispatchActivatedShortcut(const std::string& shortcutId) {
    if (shortcutId == "yanlv-toggle-clock") {
        if (m_onToggleClock) m_onToggleClock();
    } else if (shortcutId == "yanlv-toggle-pause") {
        if (m_onTogglePause) m_onTogglePause();
    }
}

bool HotkeyListenerLinux::HandleX11KeyPress(unsigned int keycode, unsigned int state) {
#ifdef YANLV_HAS_X11
    if (!m_x11Active) return false;
    unsigned int mods = state & (ControlMask | Mod1Mask | ShiftMask | Mod4Mask);

    if (m_keycodeClock != 0 && keycode == m_keycodeClock && mods == m_modsClock) {
        if (m_onToggleClock) m_onToggleClock();
        return true;
    }
    if (m_keycodePause != 0 && keycode == m_keycodePause && mods == m_modsPause) {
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
    if (m_x11Active) {
        m_x11Active = false;

        GdkDisplay* display = gdk_display_get_default();
        if (display && GDK_IS_X11_DISPLAY(display)) {
            gdk_window_remove_filter(nullptr, OnGdkEventFilter, this);

            Display* xdisplay = GDK_DISPLAY_XDISPLAY(display);
            Window root = static_cast<Window>(m_rootWindow);
            if (xdisplay && root) {
                gdk_x11_display_error_trap_push(display);
                for (unsigned int lockMask : kLockMasks) {
                    if (m_keycodeClock != 0) {
                        XUngrabKey(xdisplay, static_cast<int>(m_keycodeClock), m_modsClock | lockMask, root);
                    }
                    if (m_keycodePause != 0) {
                        XUngrabKey(xdisplay, static_cast<int>(m_keycodePause), m_modsPause | lockMask, root);
                    }
                }
                XSync(xdisplay, False);
                gdk_x11_display_error_trap_pop_ignored(display);
            }
        }
    }
#endif
    ShutdownWaylandPortal();
    m_keycodeClock = 0;
    m_keycodePause = 0;
    m_modsClock = 0;
    m_modsPause = 0;
    m_rootWindow = 0;
    m_onToggleClock = nullptr;
    m_onTogglePause = nullptr;
}

} // namespace linux_ui
} // namespace yanlv
