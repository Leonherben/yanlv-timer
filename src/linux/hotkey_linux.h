#pragma once

#include <functional>

namespace yanlv {
namespace linux_ui {

/// Linux X11 global hotkey listener (Ctrl+Alt+Y toggle clock, Ctrl+Alt+P pause/resume).
/// Safely becomes a no-op under Wayland or headless displays without X11.
class HotkeyListenerLinux {
public:
    static HotkeyListenerLinux& Instance();

    void Initialize(std::function<void()> onToggleClock,
                    std::function<void()> onTogglePause);
    void Shutdown();

    bool HandleX11KeyPress(unsigned int keycode, unsigned int state);

private:
    HotkeyListenerLinux() = default;
    ~HotkeyListenerLinux();
    HotkeyListenerLinux(const HotkeyListenerLinux&) = delete;
    HotkeyListenerLinux& operator=(const HotkeyListenerLinux&) = delete;

    std::function<void()> m_onToggleClock;
    std::function<void()> m_onTogglePause;
    unsigned int m_keycodeY = 0;
    unsigned int m_keycodeP = 0;
    unsigned long m_rootWindow = 0;
    bool m_active = false;
};

} // namespace linux_ui
} // namespace yanlv
