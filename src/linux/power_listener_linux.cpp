#include "src/linux/power_listener_linux.h"
#include "src/core/timer_engine.h"

namespace yanlv {
namespace linux_ui {

PowerListenerLinux& PowerListenerLinux::Instance() {
    static PowerListenerLinux instance;
    return instance;
}

PowerListenerLinux::~PowerListenerLinux() {
    Shutdown();
}

bool PowerListenerLinux::Initialize() {
    if (m_conn) return true;

    GError* err = nullptr;
    m_conn.reset(g_bus_get_sync(G_BUS_TYPE_SYSTEM, nullptr, &err));
    if (!m_conn) {
        if (err) g_error_free(err);
        return false;
    }

    m_subId = g_dbus_connection_signal_subscribe(
        m_conn.get(),
        "org.freedesktop.login1",
        "org.freedesktop.login1.Manager",
        "PrepareForSleep",
        "/org/freedesktop/login1",
        nullptr,
        G_DBUS_SIGNAL_FLAGS_NONE,
        OnPrepareForSleep,
        this,
        nullptr
    );
    return m_subId != 0;
}

void PowerListenerLinux::Shutdown() {
    if (m_conn && m_subId != 0) {
        g_dbus_connection_signal_unsubscribe(m_conn.get(), m_subId);
        m_subId = 0;
    }
    m_conn.reset();
}

void PowerListenerLinux::OnPrepareForSleep(
    GDBusConnection* /*connection*/,
    const gchar* /*senderName*/,
    const gchar* /*objectPath*/,
    const gchar* /*interfaceName*/,
    const gchar* /*signalName*/,
    GVariant* parameters,
    gpointer /*userData*/) {
    if (!parameters) return;
    gboolean goingToSleep = FALSE;
    g_variant_get(parameters, "(b)", &goingToSleep);
    if (goingToSleep) {
        TimerEngine::Instance().OnSystemSleep();
    } else {
        TimerEngine::Instance().OnSystemWake();
    }
}

} // namespace linux_ui
} // namespace yanlv
