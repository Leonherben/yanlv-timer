#pragma once

#include "src/core/timer_types.h"
#include <libayatana-appindicator/app-indicator.h>
#include <gtk/gtk.h>
#include <functional>
#include <string>

namespace yanlv {
namespace linux_ui {

struct TrayCallbacks {
    std::function<void()> onToggleClock;
    std::function<void()> onStartStudy;
    std::function<void()> onPauseResume;
    std::function<void()> onAbort;
    std::function<void()> onCancel;
    std::function<void()> onOpenManagement;
    std::function<void()> onCheckUpdate;
    std::function<void()> onQuit;
};

class TrayIconGtk {
public:
    static TrayIconGtk& Instance();

    bool Initialize(const TrayCallbacks& callbacks);
    void Shutdown();
    void RefreshMenu(TimerState state, bool clockVisible);
    void SetTooltipLabel(const std::string& label);

private:
    TrayIconGtk() = default;
    ~TrayIconGtk();
    TrayIconGtk(const TrayIconGtk&) = delete;
    TrayIconGtk& operator=(const TrayIconGtk&) = delete;

    AppIndicator* m_indicator = nullptr;
    GtkWidget* m_menu = nullptr;
    TrayCallbacks m_callbacks;
    TimerState m_lastState = TimerState::Idle;
    bool m_lastClockVisible = true;
    bool m_menuBuilt = false;
    std::string m_lastLabel;
};

} // namespace linux_ui
} // namespace yanlv
