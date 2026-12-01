#pragma once

#include "src/core/timer_types.h"
#include "src/linux/gtk_utils.h"
#include <gtk/gtk.h>
#include <cstdint>
#include <functional>
#include <string>

namespace yanlv {
namespace linux_ui {

class FloatingClockGtk {
public:
    static FloatingClockGtk& Instance();

    bool Create();
    void Destroy();
    void Show();
    void Hide();
    void ToggleVisibility();
    bool IsVisible() const;

    void SetPosition(int x, int y);
    void GetPosition(int& x, int& y) const;
    void SetAlwaysOnTop(bool onTop);
    bool IsAlwaysOnTop() const { return m_alwaysOnTop; }

    void UpdateDisplay(int64_t remainingSeconds, TimerState state);
    void ApplyConfig(const AppConfig& config);
    GtkWindow* GetGtkWindow() const { return m_window ? GTK_WINDOW(m_window) : nullptr; }

    void SetOnQuickStartRequested(std::function<void()> cb) { m_onQuickStart = std::move(cb); }
    void SetOnOpenManagementRequested(std::function<void()> cb) { m_onOpenManagement = std::move(cb); }
    void SetOnCheckUpdateRequested(std::function<void()> cb) { m_onCheckUpdate = std::move(cb); }
    void SetOnQuitRequested(std::function<void()> cb) { m_onQuit = std::move(cb); }
    void SetOnVisibilityChanged(std::function<void(bool)> cb) { m_onVisibilityChanged = std::move(cb); }

private:
    FloatingClockGtk() = default;
    ~FloatingClockGtk();
    FloatingClockGtk(const FloatingClockGtk&) = delete;
    FloatingClockGtk& operator=(const FloatingClockGtk&) = delete;

    static gboolean OnDraw(GtkWidget* widget, cairo_t* cr, gpointer userData);
    static gboolean OnButtonPress(GtkWidget* widget, GdkEventButton* event, gpointer userData);
    static gboolean OnMotionNotify(GtkWidget* widget, GdkEventMotion* event, gpointer userData);
    static gboolean OnButtonRelease(GtkWidget* widget, GdkEventButton* event, gpointer userData);

    void DrawCapsule(cairo_t* cr, int width, int height);
    void ShowContextMenu(const GdkEventButton* event);
    void UpdateWindowSize();
    void RebuildCachedFonts();

    GtkWidget* m_window = nullptr;
    PangoFontPtr m_statusFont;
    PangoFontPtr m_timeFont;
    bool m_isX11 = true;
    int m_width = 196;
    int m_height = 54;
    int m_posX = 120;
    int m_posY = 120;
    bool m_alwaysOnTop = true;

    int m_opacityPercent = 85;
    int m_fontSize = 22;
    std::string m_textColorHex = "#0F172A";
    double m_textR = 0.06, m_textG = 0.09, m_textB = 0.16;
    double m_accentR = 0.14, m_accentG = 0.39, m_accentB = 0.92;
    bool m_showRealTimeWhenIdle = true;

    int64_t m_currentSeconds = 25 * 60;
    TimerState m_currentState = TimerState::Idle;
    std::string m_timeString = "25:00";
    std::string m_statusString = "IDLE";
    bool m_hasRenderedOnce = false;

    bool m_pressing = false;
    bool m_isDragging = false;
    double m_dragStartRootX = 0.0;
    double m_dragStartRootY = 0.0;
    int m_dragStartWinX = 0;
    int m_dragStartWinY = 0;

    std::function<void()> m_onQuickStart;
    std::function<void()> m_onOpenManagement;
    std::function<void()> m_onCheckUpdate;
    std::function<void()> m_onQuit;
    std::function<void(bool)> m_onVisibilityChanged;
};

} // namespace linux_ui
} // namespace yanlv
