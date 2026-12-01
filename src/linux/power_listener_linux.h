#pragma once

#include "src/linux/gtk_utils.h"
#include <gio/gio.h>

namespace yanlv {
namespace linux_ui {

class PowerListenerLinux {
public:
    static PowerListenerLinux& Instance();

    bool Initialize();
    void Shutdown();

private:
    PowerListenerLinux() = default;
    ~PowerListenerLinux();
    PowerListenerLinux(const PowerListenerLinux&) = delete;
    PowerListenerLinux& operator=(const PowerListenerLinux&) = delete;

    static void OnPrepareForSleep(
        GDBusConnection* connection,
        const gchar* senderName,
        const gchar* objectPath,
        const gchar* interfaceName,
        const gchar* signalName,
        GVariant* parameters,
        gpointer userData
    );

    GObjPtr<GDBusConnection> m_conn;
    guint m_subId = 0;
};

} // namespace linux_ui
} // namespace yanlv
