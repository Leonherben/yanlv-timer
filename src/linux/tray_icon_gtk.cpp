#include "src/linux/tray_icon_gtk.h"
#include "src/linux/gtk_utils.h"

namespace yanlv {
namespace linux_ui {

namespace {
GtkWidget* AddMenuItem(GtkWidget* menu, const char* label, std::function<void()>* cb) {
    GtkWidget* item = gtk_menu_item_new_with_label(label);
    if (cb && *cb) {
        g_signal_connect(item, "activate", G_CALLBACK(+[](GtkMenuItem*, gpointer data) {
            auto fn = static_cast<std::function<void()>*>(data);
            if (fn && *fn) (*fn)();
        }), cb);
    }
    gtk_menu_shell_append(GTK_MENU_SHELL(menu), item);
    return item;
}
} // namespace

TrayIconGtk& TrayIconGtk::Instance() {
    static TrayIconGtk instance;
    return instance;
}

TrayIconGtk::~TrayIconGtk() {
    Shutdown();
}

bool TrayIconGtk::Initialize(const TrayCallbacks& callbacks) {
    if (m_indicator) return true;
    m_callbacks = callbacks;

    std::string iconPath = ResolveAssetPathUtf8("assets/app_icon.png");
    const char* iconName = iconPath.empty() ? "alarm" : iconPath.c_str();

    m_indicator = app_indicator_new(
        "yanlv-timer",
        iconName,
        APP_INDICATOR_CATEGORY_APPLICATION_STATUS
    );
    if (!m_indicator) return false;

    app_indicator_set_status(m_indicator, APP_INDICATOR_STATUS_ACTIVE);
    app_indicator_set_title(m_indicator, "言律时钟");

    m_menuBuilt = false;
    RefreshMenu(TimerState::Idle, true);
    return true;
}

void TrayIconGtk::Shutdown() {
    if (m_menu) {
        gtk_widget_destroy(m_menu);
        m_menu = nullptr;
    }
    if (m_indicator) {
        g_object_unref(m_indicator);
        m_indicator = nullptr;
    }
    m_menuBuilt = false;
}

void TrayIconGtk::RefreshMenu(TimerState state, bool clockVisible) {
    if (!m_indicator) return;
    if (m_menuBuilt && state == m_lastState && clockVisible == m_lastClockVisible) {
        return;
    }

    m_lastState = state;
    m_lastClockVisible = clockVisible;
    m_menuBuilt = true;

    if (m_menu) {
        gtk_widget_destroy(m_menu);
    }
    m_menu = gtk_menu_new();

    AddMenuItem(m_menu, clockVisible ? "隐藏悬浮时钟" : "显示悬浮时钟", &m_callbacks.onToggleClock);

    if (state == TimerState::Idle) {
        AddMenuItem(m_menu, "开始专注...", &m_callbacks.onStartStudy);
    } else if (state == TimerState::Studying) {
        AddMenuItem(m_menu, "暂停专注", &m_callbacks.onPauseResume);
        AddMenuItem(m_menu, "提前结束本轮", &m_callbacks.onAbort);
        AddMenuItem(m_menu, "取消学习 (不计入记录)", &m_callbacks.onCancel);
    } else if (state == TimerState::Paused) {
        AddMenuItem(m_menu, "继续专注", &m_callbacks.onPauseResume);
        AddMenuItem(m_menu, "提前结束本轮", &m_callbacks.onAbort);
        AddMenuItem(m_menu, "取消学习 (不计入记录)", &m_callbacks.onCancel);
    } else if (state == TimerState::Breaking) {
        AddMenuItem(m_menu, "结束本次休息", &m_callbacks.onAbort);
    }

    gtk_menu_shell_append(GTK_MENU_SHELL(m_menu), gtk_separator_menu_item_new());
    AddMenuItem(m_menu, "控制中心", &m_callbacks.onOpenManagement);
    AddMenuItem(m_menu, "检查更新...", &m_callbacks.onCheckUpdate);
    gtk_menu_shell_append(GTK_MENU_SHELL(m_menu), gtk_separator_menu_item_new());
    AddMenuItem(m_menu, "退出言律时钟", &m_callbacks.onQuit);

    gtk_widget_show_all(m_menu);
    app_indicator_set_menu(m_indicator, GTK_MENU(m_menu));
}

void TrayIconGtk::SetTooltipLabel(const std::string& label) {
    if (!m_indicator || label == m_lastLabel) return;
    m_lastLabel = label;
    app_indicator_set_label(m_indicator, label.c_str(), "");
}

} // namespace linux_ui
} // namespace yanlv
