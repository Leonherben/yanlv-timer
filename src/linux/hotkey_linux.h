#pragma once

#include <functional>
#include <string>

namespace yanlv {
namespace linux_ui {

/// Linux global hotkey listener supporting X11 (XGrabKey) and Wayland
/// (org.freedesktop.portal.GlobalShortcuts D-Bus portal) with safe no-op fallback.
class HotkeyListenerLinux {
public:
    static HotkeyListenerLinux& Instance();

    void Initialize(std::function<void()> onToggleClock,
                    std::function<void()> onTogglePause,
                    const std::string& toggleClockSpec = "Ctrl+Alt+Y",
                    const std::string& togglePauseSpec = "Ctrl+Alt+P");
    void Shutdown();

    bool HandleX11KeyPress(unsigned int keycode, unsigned int state);
    void DispatchActivatedShortcut(const std::string& shortcutId);

private:
    HotkeyListenerLinux() = default;
    ~HotkeyListenerLinux();
    HotkeyListenerLinux(const HotkeyListenerLinux&) = delete;
    HotkeyListenerLinux& operator=(const HotkeyListenerLinux&) = delete;

    bool TryInitWaylandPortal(const std::string& toggleClockSpec,
                              const std::string& togglePauseSpec);
    void ShutdownWaylandPortal();

    std::function<void()> m_onToggleClock;
    std::function<void()> m_onTogglePause;

    // X11 state
    unsigned int m_keycodeClock = 0;
    unsigned int m_keycodePause = 0;
    unsigned int m_modsClock = 0;
    unsigned int m_modsPause = 0;
    unsigned long m_rootWindow = 0;
    bool m_x11Active = false;

    // Wayland XDG Portal state
    void* m_portalConn = nullptr; // GDBusConnection*
    unsigned int m_portalSignalSubId = 0;
    unsigned int m_portalRespSubId = 0;
    std::string m_portalSessionHandle;
};

} // namespace linux_ui
} // namespace yanlv
