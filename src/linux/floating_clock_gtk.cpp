#include "src/linux/floating_clock_gtk.h"
#include "src/linux/gtk_utils.h"
#include "src/core/timer_engine.h"
#include "src/db/repository.h"
#include <gdk/gdkx.h>
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace yanlv {
namespace linux_ui {

FloatingClockGtk& FloatingClockGtk::Instance() {
    static FloatingClockGtk instance;
    return instance;
}

FloatingClockGtk::~FloatingClockGtk() {
    Destroy();
}

bool FloatingClockGtk::Create() {
    if (m_window) return true;

    m_window = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    m_isX11 = GDK_IS_X11_DISPLAY(gdk_display_get_default());
    if (!m_isX11) {
        g_message("YanlvTimer: Wayland session detected; window positioning and keep-above depend on compositor policy.");
    }
    gtk_window_set_title(GTK_WINDOW(m_window), "言律时钟 - 悬浮");
    gtk_window_set_decorated(GTK_WINDOW(m_window), FALSE);
    gtk_window_set_resizable(GTK_WINDOW(m_window), FALSE);
    gtk_window_set_skip_taskbar_hint(GTK_WINDOW(m_window), TRUE);
    gtk_window_set_skip_pager_hint(GTK_WINDOW(m_window), TRUE);
    gtk_window_set_type_hint(GTK_WINDOW(m_window), GDK_WINDOW_TYPE_HINT_UTILITY);
    gtk_window_set_accept_focus(GTK_WINDOW(m_window), FALSE);
    gtk_widget_set_app_paintable(m_window, TRUE);

    GdkScreen* screen = gtk_widget_get_screen(m_window);
    GdkVisual* visual = gdk_screen_get_rgba_visual(screen);
    if (visual) {
        gtk_widget_set_visual(m_window, visual);
    }

    gtk_widget_add_events(
        m_window,
        GDK_BUTTON_PRESS_MASK | GDK_BUTTON_RELEASE_MASK | GDK_POINTER_MOTION_MASK
    );

    g_signal_connect(m_window, "draw", G_CALLBACK(OnDraw), this);
    g_signal_connect(m_window, "button-press-event", G_CALLBACK(OnButtonPress), this);
    g_signal_connect(m_window, "motion-notify-event", G_CALLBACK(OnMotionNotify), this);
    g_signal_connect(m_window, "button-release-event", G_CALLBACK(OnButtonRelease), this);

    UpdateWindowSize();
    RebuildCachedFonts();
    gtk_window_move(GTK_WINDOW(m_window), m_posX, m_posY);
    gtk_window_set_keep_above(GTK_WINDOW(m_window), m_alwaysOnTop ? TRUE : FALSE);
    return true;
}

void FloatingClockGtk::Destroy() {
    m_statusFont.reset();
    m_timeFont.reset();
    if (m_window) {
        gtk_widget_destroy(m_window);
        m_window = nullptr;
    }
}

void FloatingClockGtk::RebuildCachedFonts() {
    PangoFontPtr sf(pango_font_description_new());
    pango_font_description_set_family(sf.get(), "Sans");
    pango_font_description_set_weight(sf.get(), PANGO_WEIGHT_SEMIBOLD);
    pango_font_description_set_absolute_size(sf.get(), (m_fontSize >= 26 ? 11.5 : 10.5) * PANGO_SCALE);
    m_statusFont = std::move(sf);

    PangoFontPtr tf(pango_font_description_new());
    pango_font_description_set_family(tf.get(), "Sans");
    pango_font_description_set_weight(tf.get(), PANGO_WEIGHT_BOLD);
    pango_font_description_set_absolute_size(tf.get(), m_fontSize * PANGO_SCALE);
    m_timeFont = std::move(tf);
}

void FloatingClockGtk::Show() {
    if (!m_window) Create();
    gtk_widget_show_all(m_window);
    gtk_window_move(GTK_WINDOW(m_window), m_posX, m_posY);
    gtk_window_set_keep_above(GTK_WINDOW(m_window), m_alwaysOnTop ? TRUE : FALSE);
    gtk_widget_queue_draw(m_window);
    if (m_onVisibilityChanged) m_onVisibilityChanged(true);
}

void FloatingClockGtk::Hide() {
    if (m_window) {
        gtk_widget_hide(m_window);
        if (m_onVisibilityChanged) m_onVisibilityChanged(false);
    }
}

void FloatingClockGtk::ToggleVisibility() {
    if (IsVisible()) Hide();
    else Show();
}

bool FloatingClockGtk::IsVisible() const {
    return m_window && gtk_widget_get_visible(m_window);
}

void FloatingClockGtk::SetPosition(int x, int y) {
    m_posX = x;
    m_posY = y;
    if (m_window) {
        gtk_window_move(GTK_WINDOW(m_window), m_posX, m_posY);
    }
}

void FloatingClockGtk::GetPosition(int& x, int& y) const {
    if (m_window && gtk_widget_get_realized(m_window)) {
        int wx = m_posX, wy = m_posY;
        gtk_window_get_position(GTK_WINDOW(m_window), &wx, &wy);
        x = wx;
        y = wy;
    } else {
        x = m_posX;
        y = m_posY;
    }
}

void FloatingClockGtk::SetAlwaysOnTop(bool onTop) {
    m_alwaysOnTop = onTop;
    if (m_window) {
        gtk_window_set_keep_above(GTK_WINDOW(m_window), onTop ? TRUE : FALSE);
    }
}

void FloatingClockGtk::UpdateWindowSize() {
    int targetW = 196;
    int targetH = 54;
    if (m_fontSize <= 18) { targetW = 176; targetH = 48; }
    else if (m_fontSize <= 22) { targetW = 196; targetH = 54; }
    else if (m_fontSize <= 26) { targetW = 224; targetH = 60; }
    else { targetW = 258; targetH = 68; }

    m_width = targetW;
    m_height = targetH;
    if (m_window) {
        gtk_widget_set_size_request(m_window, m_width, m_height);
        gtk_window_resize(GTK_WINDOW(m_window), m_width, m_height);
    }
}

void FloatingClockGtk::ApplyConfig(const AppConfig& config) {
    m_opacityPercent = std::clamp(config.clockOpacityPercent, 0, 100);
    m_fontSize = config.clockFontSize > 0 ? config.clockFontSize : 22;
    m_textColorHex = config.clockTextColor.empty() ? "#0F172A" : config.clockTextColor;
    unsigned int r = 15, g = 23, b = 42;
    utils::ParseHexRgb(m_textColorHex, r, g, b);
    m_textR = r / 255.0;
    m_textG = g / 255.0;
    m_textB = b / 255.0;
    m_showRealTimeWhenIdle = config.showRealTimeWhenIdle;
    SetAlwaysOnTop(config.alwaysOnTop);
    UpdateWindowSize();
    RebuildCachedFonts();

    m_hasRenderedOnce = false;
    UpdateDisplay(m_currentSeconds, m_currentState);
}

void FloatingClockGtk::UpdateDisplay(int64_t remainingSeconds, TimerState state) {
    std::string newTimeString;
    std::string newStatusString;
    double ar = 0.14, ag = 0.39, ab = 0.92;

    if (state == TimerState::Idle && m_showRealTimeWhenIdle) {
        std::time_t now = std::time(nullptr);
        std::tm localTm{};
        utils::LocalTimeSafe(now, localTm);
        char buf[32] = {0};
        std::snprintf(buf, sizeof(buf), "%02d:%02d:%02d", localTm.tm_hour, localTm.tm_min, localTm.tm_sec);
        newTimeString = buf;
        newStatusString = "CLOCK";
    } else {
        int64_t hrs = remainingSeconds / 3600;
        int64_t mins = (remainingSeconds % 3600) / 60;
        int64_t secs = remainingSeconds % 60;
        char buf[32] = {0};
        if (hrs > 0) {
            std::snprintf(buf, sizeof(buf), "%02lld:%02lld:%02lld",
                          static_cast<long long>(hrs), static_cast<long long>(mins), static_cast<long long>(secs));
        } else {
            std::snprintf(buf, sizeof(buf), "%02lld:%02lld",
                          static_cast<long long>(mins), static_cast<long long>(secs));
        }
        newTimeString = buf;

        switch (state) {
        case TimerState::Idle:
            newStatusString = "IDLE";
            ar = 0.23; ag = 0.51; ab = 0.96;
            break;
        case TimerState::Studying:
            newStatusString = "FOCUS";
            ar = 0.14; ag = 0.39; ab = 0.92;
            break;
        case TimerState::Paused:
            newStatusString = "PAUSE";
            ar = 0.92; ag = 0.55; ab = 0.10;
            break;
        case TimerState::BreakPending:
            newStatusString = "BREAK";
            ar = 0.224; ag = 0.773; ab = 0.733;
            break;
        case TimerState::Breaking:
            newStatusString = "REST";
            ar = 0.224; ag = 0.773; ab = 0.733;
            break;
        }
    }

    bool changed = !m_hasRenderedOnce
                || state != m_currentState
                || newTimeString != m_timeString
                || newStatusString != m_statusString;

    m_currentSeconds = remainingSeconds;
    m_currentState = state;
    m_timeString = std::move(newTimeString);
    m_statusString = std::move(newStatusString);
    m_accentR = ar;
    m_accentG = ag;
    m_accentB = ab;

    if (!changed) return;

    m_hasRenderedOnce = true;
    if (m_window && gtk_widget_get_visible(m_window)) {
        gtk_widget_queue_draw(m_window);
    }
}

void FloatingClockGtk::DrawCapsule(cairo_t* cr, int width, int height) {
    if (!m_statusFont || !m_timeFont) {
        RebuildCachedFonts();
    }

    cairo_save(cr);
    cairo_set_operator(cr, CAIRO_OPERATOR_SOURCE);
    cairo_set_source_rgba(cr, 0.0, 0.0, 0.0, 0.0);
    cairo_paint(cr);
    cairo_set_operator(cr, CAIRO_OPERATOR_OVER);

    CapsuleDrawParams params;
    params.opacityPercent = m_opacityPercent;
    params.textR = m_textR;
    params.textG = m_textG;
    params.textB = m_textB;
    params.accentR = m_accentR;
    params.accentG = m_accentG;
    params.accentB = m_accentB;
    params.statusText = m_statusString;
    params.timeText = m_timeString;

    DrawClockCapsule(cr, width, height, params, m_statusFont.get(), m_timeFont.get());
    cairo_restore(cr);
}

gboolean FloatingClockGtk::OnDraw(GtkWidget* widget, cairo_t* cr, gpointer userData) {
    auto* self = static_cast<FloatingClockGtk*>(userData);
    GtkAllocation alloc{};
    gtk_widget_get_allocation(widget, &alloc);
    self->DrawCapsule(cr, alloc.width, alloc.height);
    return FALSE;
}

gboolean FloatingClockGtk::OnButtonPress(GtkWidget* widget, GdkEventButton* event, gpointer userData) {
    auto* self = static_cast<FloatingClockGtk*>(userData);
    if (event->button == 1 && event->type == GDK_BUTTON_PRESS) {
        self->m_pressing = true;
        self->m_isDragging = false;
        self->m_dragStartRootX = event->x_root;
        self->m_dragStartRootY = event->y_root;
        gtk_window_get_position(GTK_WINDOW(widget), &self->m_dragStartWinX, &self->m_dragStartWinY);
        return TRUE;
    }
    if (event->button == 3 && event->type == GDK_BUTTON_PRESS) {
        self->ShowContextMenu(event);
        return TRUE;
    }
    return FALSE;
}

gboolean FloatingClockGtk::OnMotionNotify(GtkWidget* /*widget*/, GdkEventMotion* event, gpointer userData) {
    auto* self = static_cast<FloatingClockGtk*>(userData);
    if (!self->m_pressing) return FALSE;

    int dx = static_cast<int>(std::round(event->x_root - self->m_dragStartRootX));
    int dy = static_cast<int>(std::round(event->y_root - self->m_dragStartRootY));
    if (!self->m_isDragging && (std::abs(dx) > 3 || std::abs(dy) > 3)) {
        self->m_isDragging = true;
    }
    if (self->m_isDragging) {
        self->SetPosition(self->m_dragStartWinX + dx, self->m_dragStartWinY + dy);
    }
    return TRUE;
}

gboolean FloatingClockGtk::OnButtonRelease(GtkWidget* /*widget*/, GdkEventButton* event, gpointer userData) {
    auto* self = static_cast<FloatingClockGtk*>(userData);
    if (event->button != 1 || !self->m_pressing) return FALSE;

    self->m_pressing = false;
    if (self->m_isDragging) {
        self->m_isDragging = false;
        int sx = 0, sy = 0;
        self->GetPosition(sx, sy);
        self->m_posX = sx;
        self->m_posY = sy;
        Repository::Instance().SaveClockPosition(sx, sy, self->m_alwaysOnTop);
    } else {
        TimerState st = TimerEngine::Instance().GetState();
        if (st == TimerState::Idle) {
            if (self->m_onQuickStart) self->m_onQuickStart();
        } else if (st == TimerState::Studying) {
            TimerEngine::Instance().Pause();
        } else if (st == TimerState::Paused) {
            TimerEngine::Instance().Resume();
        }
    }
    return TRUE;
}

void FloatingClockGtk::ShowContextMenu(const GdkEventButton* event) {
    GtkWidget* menu = gtk_menu_new();
    TimerState st = TimerEngine::Instance().GetState();

    auto appendAction = [&](const char* title, GCallback cb) {
        GtkWidget* item = gtk_menu_item_new_with_label(title);
        g_signal_connect(item, "activate", cb, this);
        gtk_menu_shell_append(GTK_MENU_SHELL(menu), item);
    };

    if (st == TimerState::Idle) {
        appendAction("开始专注", G_CALLBACK(+[](GtkMenuItem*, gpointer d) {
            auto* s = static_cast<FloatingClockGtk*>(d);
            if (s->m_onQuickStart) s->m_onQuickStart();
        }));
    } else if (st == TimerState::Studying) {
        appendAction("暂停专注", G_CALLBACK(+[](GtkMenuItem*, gpointer) {
            TimerEngine::Instance().Pause();
        }));
        appendAction("提前结束 (计入记录)", G_CALLBACK(+[](GtkMenuItem*, gpointer) {
            TimerEngine::Instance().Abort();
        }));
        appendAction("取消学习 (不计入记录)", G_CALLBACK(+[](GtkMenuItem*, gpointer) {
            TimerEngine::Instance().CancelStudy();
        }));
    } else if (st == TimerState::Paused) {
        appendAction("继续专注", G_CALLBACK(+[](GtkMenuItem*, gpointer) {
            TimerEngine::Instance().Resume();
        }));
        appendAction("提前结束 (计入记录)", G_CALLBACK(+[](GtkMenuItem*, gpointer) {
            TimerEngine::Instance().Abort();
        }));
        appendAction("取消学习 (不计入记录)", G_CALLBACK(+[](GtkMenuItem*, gpointer) {
            TimerEngine::Instance().CancelStudy();
        }));
    } else if (st == TimerState::Breaking) {
        appendAction("结束本次休息", G_CALLBACK(+[](GtkMenuItem*, gpointer) {
            TimerEngine::Instance().SkipBreak();
        }));
    }

    gtk_menu_shell_append(GTK_MENU_SHELL(menu), gtk_separator_menu_item_new());

    appendAction("控制中心", G_CALLBACK(+[](GtkMenuItem*, gpointer d) {
        auto* s = static_cast<FloatingClockGtk*>(d);
        if (s->m_onOpenManagement) s->m_onOpenManagement();
    }));

    appendAction("检查更新", G_CALLBACK(+[](GtkMenuItem*, gpointer d) {
        auto* s = static_cast<FloatingClockGtk*>(d);
        if (s->m_onCheckUpdate) s->m_onCheckUpdate();
    }));

    GtkWidget* topItem = gtk_check_menu_item_new_with_label("窗口置顶");
    gtk_check_menu_item_set_active(GTK_CHECK_MENU_ITEM(topItem), m_alwaysOnTop ? TRUE : FALSE);
    auto onTopToggled = +[](GtkCheckMenuItem* item, gpointer d) {
        auto* s = static_cast<FloatingClockGtk*>(d);
        s->SetAlwaysOnTop(gtk_check_menu_item_get_active(item) == TRUE);
        int sx = 0;
        int sy = 0;
        s->GetPosition(sx, sy);
        Repository::Instance().SaveClockPosition(sx, sy, s->m_alwaysOnTop);
    };
    g_signal_connect(topItem, "toggled", G_CALLBACK(onTopToggled), this);
    gtk_menu_shell_append(GTK_MENU_SHELL(menu), topItem);

    appendAction("隐藏时钟 (可在托盘唤醒)", G_CALLBACK(+[](GtkMenuItem*, gpointer d) {
        static_cast<FloatingClockGtk*>(d)->Hide();
    }));

    gtk_menu_shell_append(GTK_MENU_SHELL(menu), gtk_separator_menu_item_new());

    appendAction("退出言律时钟", G_CALLBACK(+[](GtkMenuItem*, gpointer d) {
        auto* s = static_cast<FloatingClockGtk*>(d);
        if (s->m_onQuit) s->m_onQuit();
    }));

    auto onMenuDone = +[](GtkMenuShell* shell, gpointer) {
        g_idle_add(+[](gpointer w) -> gboolean {
            gtk_widget_destroy(GTK_WIDGET(w));
            return G_SOURCE_REMOVE;
        }, shell);
    };
    g_signal_connect(menu, "selection-done", G_CALLBACK(onMenuDone), nullptr);

    gtk_widget_show_all(menu);
    gtk_menu_popup_at_pointer(GTK_MENU(menu), reinterpret_cast<const GdkEvent*>(event));
}

} // namespace linux_ui
} // namespace yanlv
