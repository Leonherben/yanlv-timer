#include "src/core/app_controller.h"
#include "src/core/timer_engine.h"
#include "src/db/repository.h"
#include "src/utils/platform_utils.h"
#include "src/utils/updater.h"
#include "src/linux/gtk_utils.h"
#include "src/linux/gtk_styles.h"
#include "src/linux/floating_clock_gtk.h"
#include "src/linux/quick_start_gtk.h"
#include "src/linux/management_window_gtk.h"
#include "src/linux/break_fullscreen_gtk.h"
#include "src/linux/tray_icon_gtk.h"
#include "src/linux/power_listener_linux.h"
#include "src/linux/hotkey_linux.h"

#include <gtk/gtk.h>
#include <glib-unix.h>
#include <atomic>
#include <cstdio>
#include <filesystem>
#include <thread>

namespace yanlv {
namespace linux_ui {

namespace {

bool g_breakPromptOpen = false;
std::atomic<bool> g_updateChecking{false};
guint g_tickTimerId = 0;
int g_tickIntervalMs = 0;
std::atomic<bool> g_showRealTimeIdle{true};
GApplication* g_app = nullptr;

void SyncLinuxTickTimer(TimerState state, bool showRealTime) {
    int wanted = AppController::RecommendedTickIntervalMs(state, showRealTime);
    if (wanted == g_tickIntervalMs && g_tickTimerId != 0) {
        return;
    }
    if (g_tickTimerId != 0) {
        g_source_remove(g_tickTimerId);
        g_tickTimerId = 0;
    }
    g_tickIntervalMs = wanted;
    g_tickTimerId = g_timeout_add(static_cast<guint>(wanted), +[](gpointer) -> gboolean {
        TimerEngine::Instance().Update();
        return G_SOURCE_CONTINUE;
    }, nullptr);
}

void SendLinuxNotification(const char* id, const char* title, const char* body) {
    if (!g_app) return;
    GObjPtr<GNotification> notif(g_notification_new(title));
    g_notification_set_body(notif.get(), body);
    g_notification_set_priority(notif.get(), G_NOTIFICATION_PRIORITY_HIGH);
    g_application_send_notification(g_app, id, notif.get());
}

class LinuxPlatformHost final : public IPlatformHost {
public:
    void UpdateClockDisplay(int64_t remainingSeconds, TimerState state) override {
        FloatingClockGtk::Instance().UpdateDisplay(remainingSeconds, state);
    }
    void UpdateBreakCountdown(int64_t remainingSeconds) override {
        if (BreakFullscreenGtk::Instance().IsActive()) {
            BreakFullscreenGtk::Instance().UpdateCountdown(remainingSeconds);
        }
    }
    void UpdateTrayTooltip(TimerState state, int64_t remainingSeconds) override {
        if (state == TimerState::Idle || state == TimerState::BreakPending) {
            TrayIconGtk::Instance().SetTooltipLabel("");
            return;
        }
        int64_t clamped = remainingSeconds > 0 ? remainingSeconds : 0;
        long long mins = static_cast<long long>(clamped / 60);
        long long secs = static_cast<long long>(clamped % 60);
        const char* prefix = (state == TimerState::Studying) ? "FOCUS"
                           : (state == TimerState::Paused ? "PAUSE" : "REST");
        char tipBuf[64] = {0};
        std::snprintf(tipBuf, sizeof(tipBuf), "%s %02lld:%02lld", prefix, mins, secs);
        TrayIconGtk::Instance().SetTooltipLabel(tipBuf);
    }
    void OnTimerStateChanged(TimerState newState) override {
        TrayIconGtk::Instance().RefreshMenu(newState, FloatingClockGtk::Instance().IsVisible());
        SyncLinuxTickTimer(newState, g_showRealTimeIdle.load());
    }
    void ShowBreakView(const std::wstring& mediaPath, bool videoMuted) override {
        FloatingClockGtk::Instance().Hide();
        BreakFullscreenGtk::Instance().ShowBreak(utils::WideToUtf8(mediaPath), videoMuted);
    }
    void CloseBreakView() override {
        BreakFullscreenGtk::Instance().CloseBreak();
    }
    void RequestBreakPromptAsync() override {
        g_idle_add(+[](gpointer) -> gboolean {
            if (!g_breakPromptOpen && TimerEngine::Instance().GetState() == TimerState::BreakPending) {
                SendLinuxNotification(
                    "yanlv-break-prompt",
                    "言律时钟 - 专注完成",
                    "本轮专注已达计划时长，请注意休息！"
                );
                g_breakPromptOpen = true;
                GtkWidget* dlg = gtk_message_dialog_new(
                    nullptr, GTK_DIALOG_MODAL, GTK_MESSAGE_QUESTION, GTK_BUTTONS_YES_NO,
                    "学习完成提醒");
                gtk_message_dialog_format_secondary_text(
                    GTK_MESSAGE_DIALOG(dlg), "太棒了，本轮学习已顺利完成！\n是否立即开启五分钟全屏放松休息？");
                gtk_window_set_keep_above(GTK_WINDOW(dlg), TRUE);
                int res = gtk_dialog_run(GTK_DIALOG(dlg));
                gtk_widget_destroy(dlg);
                g_breakPromptOpen = false;
                TimerEngine::Instance().ConfirmBreak(res == GTK_RESPONSE_YES);
            }
            return G_SOURCE_REMOVE;
        }, nullptr);
    }
    void ShowClockAfterBreak(int64_t defaultDurationSeconds) override {
        auto& clk = FloatingClockGtk::Instance();
        clk.Show();
        clk.UpdateDisplay(defaultDurationSeconds, TimerState::Idle);
        SendLinuxNotification(
            "yanlv-break-finished",
            "言律时钟 - 休息结束",
            "休息时间结束，可以开始下一轮专注了。"
        );
    }
    void OnPomodoroAutoRestarted(int64_t /*categoryId*/, int64_t durationSeconds) override {
        auto& clk = FloatingClockGtk::Instance();
        clk.Show();
        clk.UpdateDisplay(durationSeconds, TimerState::Studying);
        SendLinuxNotification(
            "yanlv-pomodoro-loop",
            "言律时钟 - 番茄钟自动连播",
            "休息已结束，已自动开启下一轮专注！"
        );
    }
};

LinuxPlatformHost g_linuxHost;
AppController g_controller;

void CheckUpdatesAsyncLinux(GtkWindow* parent) {
    if (g_updateChecking.exchange(true)) return;

    std::thread([parent]() {
        UpdateInfo info = Updater::CheckForUpdatesSync();
        auto* payload = new UpdateInfo(std::move(info));

        g_idle_add(+[](gpointer data) -> gboolean {
            std::unique_ptr<UpdateInfo> infoPtr(static_cast<UpdateInfo*>(data));
            g_updateChecking.store(false);

            if (!infoPtr->errorMessage.empty()) {
                GtkWidget* dlg = gtk_message_dialog_new(
                    nullptr, GTK_DIALOG_MODAL, GTK_MESSAGE_WARNING, GTK_BUTTONS_YES_NO,
                    "检查更新失败 - 言律时钟");
                std::string body = utils::WideToUtf8(infoPtr->errorMessage)
                                 + "\n\n是否直接前往 GitHub 仓库主页查看最新动态？";
                gtk_message_dialog_format_secondary_text(GTK_MESSAGE_DIALOG(dlg), "%s", body.c_str());
                gtk_window_set_keep_above(GTK_WINDOW(dlg), TRUE);
                int res = gtk_dialog_run(GTK_DIALOG(dlg));
                gtk_widget_destroy(dlg);
                if (res == GTK_RESPONSE_YES) {
                    OpenWithSystemHandler("https://github.com/Leonherben/yanlv-timer/releases");
                }
                return G_SOURCE_REMOVE;
            }

            if (infoPtr->hasUpdate) {
                std::string title = utils::WideToUtf8(
                    infoPtr->releaseTitle.empty() ? infoPtr->latestVersion : infoPtr->releaseTitle);
                std::string body = "当前版本：" + utils::WideToUtf8(infoPtr->currentVersion)
                                 + "\n最新版本：" + utils::WideToUtf8(infoPtr->latestVersion);
                std::string notes = utils::WideToUtf8(infoPtr->releaseNotes);
                if (!notes.empty()) {
                    if (notes.size() > 300) notes = notes.substr(0, 300) + "...";
                    body += "\n\n更新说明：\n" + notes;
                }
                body += "\n\n是否立即前往 GitHub 下载最新版？";

                GtkWidget* dlg = gtk_message_dialog_new(
                    nullptr, GTK_DIALOG_MODAL, GTK_MESSAGE_INFO, GTK_BUTTONS_YES_NO,
                    "发现新版本：%s", title.c_str());
                gtk_message_dialog_format_secondary_text(GTK_MESSAGE_DIALOG(dlg), "%s", body.c_str());
                gtk_window_set_keep_above(GTK_WINDOW(dlg), TRUE);
                int res = gtk_dialog_run(GTK_DIALOG(dlg));
                gtk_widget_destroy(dlg);
                if (res == GTK_RESPONSE_YES) {
                    OpenWithSystemHandler(utils::WideToUtf8(infoPtr->releaseUrl));
                }
            } else {
                std::string body = "您当前使用的是最新版本 (" + utils::WideToUtf8(infoPtr->currentVersion)
                                 + ")！\n无需更新。\n\n所有学习记录与个性化设置均保存在 ~/.local/share/YanlvTimer 中。";
                ShowMessageBox(nullptr, GTK_MESSAGE_INFO, GTK_BUTTONS_OK,
                               "检查更新 - 言律时钟", body);
            }
            return G_SOURCE_REMOVE;
        }, payload);
        (void)parent;
    }).detach();
}

void QuitApplication(GtkApplication* app) {
    if (g_tickTimerId != 0) {
        g_source_remove(g_tickTimerId);
        g_tickTimerId = 0;
    }
    g_tickIntervalMs = 0;

    g_controller.Shutdown();
    auto& clock = FloatingClockGtk::Instance();
    int saveX = 100, saveY = 100;
    clock.GetPosition(saveX, saveY);
    Repository::Instance().SaveClockPosition(saveX, saveY, clock.IsAlwaysOnTop());

    AppConfig exitCfg;
    if (Repository::Instance().LoadConfig(exitCfg) && !exitCfg.syncFolderPath.empty()) {
        SyncSummary exitSync;
        Repository::Instance().SyncWithFolder(exitCfg.syncFolderPath, exitSync);
    }

    BreakFullscreenGtk::Instance().CloseBreak();
    QuickStartGtk::Instance().Destroy();
    ManagementWindowGtk::Instance().Destroy();
    clock.Destroy();
    HotkeyListenerLinux::Instance().Shutdown();
    TrayIconGtk::Instance().Shutdown();
    PowerListenerLinux::Instance().Shutdown();
    Repository::Instance().Close();

    g_app = nullptr;
    g_application_quit(G_APPLICATION(app));
}

void OnAppStartup(GtkApplication* app, gpointer /*userData*/) {
    g_app = G_APPLICATION(app);
    ApplyModernGtkTheme();

    std::string dataDir = GetLinuxDataDirUtf8();
    std::error_code ec;
    std::filesystem::create_directories(dataDir, ec);
    std::string dbPath = dataDir + "/yanlv.db";

    Repository::Instance().Initialize(utils::Utf8ToWide(dbPath));

    AppConfig config;
    Repository::Instance().LoadConfig(config);
    g_showRealTimeIdle.store(config.showRealTimeWhenIdle);
    if (!config.syncFolderPath.empty()) {
        SyncSummary bootSync;
        Repository::Instance().SyncWithFolder(config.syncFolderPath, bootSync);
    }

    auto& engine = TimerEngine::Instance();
    PowerListenerLinux::Instance().Initialize();

    auto& clock = FloatingClockGtk::Instance();
    clock.SetPosition(config.clockPosX, config.clockPosY);
    clock.SetAlwaysOnTop(config.alwaysOnTop);
    clock.Create();
    clock.ApplyConfig(config);
    clock.Show();
    clock.UpdateDisplay(config.lastDurationSeconds, TimerState::Idle);

    auto openQuickStart = [&]() {
        int x = 100, y = 100;
        clock.GetPosition(x, y);
        clock.Show();
        QuickStartGtk::Instance().ShowNear(x, y);
    };

    auto registerHotkeys = [](const std::string& toggleSpec, const std::string& pauseSpec) {
        HotkeyListenerLinux::Instance().Initialize(
            []() { FloatingClockGtk::Instance().ToggleVisibility(); },
            []() {
                auto& eng = TimerEngine::Instance();
                TimerState st = eng.GetState();
                if (st == TimerState::Studying && eng.Pause()) {
                    SendLinuxNotification("yanlv-hotkey-pause", "言律时钟", "专注已暂停");
                } else if (st == TimerState::Paused && eng.Resume()) {
                    SendLinuxNotification("yanlv-hotkey-pause", "言律时钟", "专注已恢复");
                }
            },
            toggleSpec,
            pauseSpec
        );
    };

    clock.SetOnQuickStartRequested(openQuickStart);
    clock.SetOnOpenManagementRequested([]() { ManagementWindowGtk::Instance().Show(); });
    clock.SetOnCheckUpdateRequested([]() { CheckUpdatesAsyncLinux(nullptr); });
    clock.SetOnQuitRequested([app]() { QuitApplication(app); });
    clock.SetOnVisibilityChanged([&](bool visible) {
        TrayIconGtk::Instance().RefreshMenu(engine.GetState(), visible);
    });

    ManagementWindowGtk::Instance().SetOnCheckUpdateRequested([]() { CheckUpdatesAsyncLinux(nullptr); });
    ManagementWindowGtk::Instance().SetOnOpenDataDirRequested([dataDir]() { OpenWithSystemHandler(dataDir); });
    ManagementWindowGtk::Instance().SetOnConfigSaved([registerHotkeys](const AppConfig& savedCfg) {
        g_showRealTimeIdle.store(savedCfg.showRealTimeWhenIdle);
        registerHotkeys(savedCfg.hotkeyToggleClock, savedCfg.hotkeyTogglePause);
        SyncLinuxTickTimer(TimerEngine::Instance().GetState(), savedCfg.showRealTimeWhenIdle);
    });

    TrayCallbacks trayCb;
    trayCb.onToggleClock = [&]() { clock.ToggleVisibility(); };
    trayCb.onStartStudy = openQuickStart;
    trayCb.onPauseResume = [&]() {
        TimerState st = engine.GetState();
        if (st == TimerState::Studying) engine.Pause();
        else if (st == TimerState::Paused) engine.Resume();
    };
    trayCb.onAbort = [&]() {
        if (engine.GetState() == TimerState::Breaking) engine.SkipBreak();
        else engine.Abort();
    };
    trayCb.onCancel = [&]() { engine.CancelStudy(); };
    trayCb.onOpenManagement = []() { ManagementWindowGtk::Instance().Show(); };
    trayCb.onCheckUpdate = []() { CheckUpdatesAsyncLinux(nullptr); };
    trayCb.onQuit = [app]() { QuitApplication(app); };
    TrayIconGtk::Instance().Initialize(trayCb);

    registerHotkeys(config.hotkeyToggleClock, config.hotkeyTogglePause);

    g_controller.Initialize(&g_linuxHost, config);

    SyncLinuxTickTimer(engine.GetState(), config.showRealTimeWhenIdle);

    // Keep application alive even if all windows are temporarily hidden to tray
    g_application_hold(G_APPLICATION(app));

    g_unix_signal_add(SIGINT, +[](gpointer data) -> gboolean {
        QuitApplication(static_cast<GtkApplication*>(data));
        return G_SOURCE_REMOVE;
    }, app);
    g_unix_signal_add(SIGTERM, +[](gpointer data) -> gboolean {
        QuitApplication(static_cast<GtkApplication*>(data));
        return G_SOURCE_REMOVE;
    }, app);
}

void OnAppActivate(GtkApplication* /*app*/, gpointer /*userData*/) {
    FloatingClockGtk::Instance().Show();
}

} // namespace
} // namespace linux_ui
} // namespace yanlv

int main(int argc, char** argv) {
    GtkApplication* app = gtk_application_new("com.leonherben.YanlvTimer", G_APPLICATION_DEFAULT_FLAGS);
    g_signal_connect(app, "startup", G_CALLBACK(yanlv::linux_ui::OnAppStartup), nullptr);
    g_signal_connect(app, "activate", G_CALLBACK(yanlv::linux_ui::OnAppActivate), nullptr);
    int status = g_application_run(G_APPLICATION(app), argc, argv);
    g_object_unref(app);
    return status;
}
