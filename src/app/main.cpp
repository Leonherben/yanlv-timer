#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shellapi.h>
#include <objbase.h>
#include <shlobj.h>
#include <atomic>
#include <string>
#include <thread>

#include "src/core/app_controller.h"
#include "src/core/timer_engine.h"
#include "src/core/power_listener.h"
#include "src/db/repository.h"
#include "src/ui/floating_clock.h"
#include "src/ui/quick_start_popup.h"
#include "src/ui/break_fullscreen.h"
#include "src/ui/management_window.h"
#include "src/ui/modern_menu.h"
#include "src/app/tray_icon.h"
#include "src/utils/updater.h"
#include "src/utils/platform_utils.h"

namespace yanlv {

namespace {
const wchar_t* const SINGLE_INSTANCE_MUTEX = L"Global\\YanlvTimer_SingleInstance_Mutex";
const wchar_t* const HIDDEN_MSG_WINDOW_CLASS = L"YanlvMessageWindowClass";
constexpr UINT WM_TRAY_CALLBACK = WM_USER + 101;
constexpr UINT WM_APP_BREAK_PROMPT = WM_APP + 1;
constexpr UINT_PTR TIMER_ID_ENGINE_TICK = 1001;
constexpr int HOTKEY_TOGGLE_CLOCK = 1;
constexpr int HOTKEY_TOGGLE_PAUSE = 2;
#ifndef MOD_NOREPEAT
#define MOD_NOREPEAT 0x4000
#endif
std::atomic<int> g_tickIntervalMs{150};
std::atomic<bool> g_showRealTimeIdle{true};

void SyncTickTimer(HWND hMsgWnd, TimerState state, bool showRealTime) {
    int wanted = AppController::RecommendedTickIntervalMs(state, showRealTime);
    if (wanted != g_tickIntervalMs.load() && hMsgWnd && IsWindow(hMsgWnd)) {
        g_tickIntervalMs.store(wanted);
        SetTimer(hMsgWnd, TIMER_ID_ENGINE_TICK, static_cast<UINT>(wanted), nullptr);
    }
}

void RegisterConfiguredHotkeys(HWND hMsgWnd, const AppConfig& cfg) {
    if (!hMsgWnd || !IsWindow(hMsgWnd)) return;
    UnregisterHotKey(hMsgWnd, HOTKEY_TOGGLE_CLOCK);
    UnregisterHotKey(hMsgWnd, HOTKEY_TOGGLE_PAUSE);

    auto regSpec = [&](int id, const std::string& raw, const char* fallback) {
        utils::HotkeySpec spec{};
        if (!utils::ParseHotkeySpec(raw, spec)) {
            utils::ParseHotkeySpec(fallback, spec);
        }
        UINT mods = MOD_NOREPEAT;
        if (spec.ctrl) mods |= MOD_CONTROL;
        if (spec.alt) mods |= MOD_ALT;
        if (spec.shift) mods |= MOD_SHIFT;
        if (spec.super) mods |= MOD_WIN;
        RegisterHotKey(hMsgWnd, id, mods, static_cast<UINT>(spec.key));
    };

    regSpec(HOTKEY_TOGGLE_CLOCK, cfg.hotkeyToggleClock, "Ctrl+Alt+Y");
    regSpec(HOTKEY_TOGGLE_PAUSE, cfg.hotkeyTogglePause, "Ctrl+Alt+P");
}
bool g_breakPromptOpen = false;

enum TrayMenuId {
    ID_TRAY_TOGGLE_CLOCK = 4001,
    ID_TRAY_START_STUDY,
    ID_TRAY_PAUSE_RESUME,
    ID_TRAY_ABORT_STUDY,
    ID_TRAY_CANCEL_STUDY,
    ID_TRAY_MANAGEMENT,
    ID_TRAY_CHECK_UPDATE,
    ID_TRAY_EXIT
};

std::wstring GetDatabasePath() {
    wchar_t appDataPath[MAX_PATH];
    if (SUCCEEDED(SHGetFolderPathW(nullptr, CSIDL_APPDATA, nullptr, 0, appDataPath))) {
        std::wstring dir = std::wstring(appDataPath) + L"\\YanlvTimer";
        CreateDirectoryW(dir.c_str(), nullptr);
        return dir + L"\\yanlv.db";
    }
    return L"yanlv.db";
}

LRESULT CALLBACK MessageWindowProc(HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam) {
    if (PowerListener::HandleWindowMessage(hWnd, uMsg, wParam, lParam)) {
        return 0;
    }

    switch (uMsg) {
    case WM_TIMER: {
        if (wParam == TIMER_ID_ENGINE_TICK) {
            TimerEngine::Instance().Update();
        }
        return 0;
    }
    case WM_HOTKEY: {
        int hkId = static_cast<int>(wParam);
        if (hkId == HOTKEY_TOGGLE_CLOCK) {
            FloatingClock::Instance().ToggleVisibility();
        } else if (hkId == HOTKEY_TOGGLE_PAUSE) {
            auto& engine = TimerEngine::Instance();
            TimerState st = engine.GetState();
            if (st == TimerState::Studying && engine.Pause()) {
                TrayIcon::Instance().ShowNotification(L"言律时钟", L"专注已暂停（Ctrl+Alt+P 恢复）");
            } else if (st == TimerState::Paused && engine.Resume()) {
                TrayIcon::Instance().ShowNotification(L"言律时钟", L"专注已恢复");
            }
        }
        return 0;
    }
    case WM_APP_BREAK_PROMPT: {
        if (!g_breakPromptOpen && TimerEngine::Instance().GetState() == TimerState::BreakPending) {
            g_breakPromptOpen = true;
            int res = MessageBoxW(
                FloatingClock::Instance().GetHwnd(),
                L"太棒了，本轮学习已顺利完成！\n是否立即开启五分钟全屏放松休息？",
                L"学习完成提醒",
                MB_YESNO | MB_ICONQUESTION | MB_TOPMOST
            );
            g_breakPromptOpen = false;
            TimerEngine::Instance().ConfirmBreak(res == IDYES);
        }
        return 0;
    }
    case WM_TRAY_CALLBACK: {
        if (lParam == WM_LBUTTONUP) {
            FloatingClock::Instance().ToggleVisibility();
        } else if (lParam == WM_RBUTTONUP) {
            POINT pt;
            GetCursorPos(&pt);

            TimerState st = TimerEngine::Instance().GetState();
            bool clockVisible = FloatingClock::Instance().IsVisible();

            std::vector<ModernMenuItem> items;
            items.push_back(ModernMenuItem::Item(ID_TRAY_TOGGLE_CLOCK, clockVisible ? L"隐藏悬浮时钟" : L"显示悬浮时钟"));

            if (st == TimerState::Idle) {
                items.push_back(ModernMenuItem::Item(ID_TRAY_START_STUDY, L"开始专注..."));
            } else if (st == TimerState::Studying) {
                items.push_back(ModernMenuItem::Item(ID_TRAY_PAUSE_RESUME, L"暂停专注"));
                items.push_back(ModernMenuItem::Item(ID_TRAY_ABORT_STUDY, L"提前结束本轮"));
                items.push_back(ModernMenuItem::Item(ID_TRAY_CANCEL_STUDY, L"取消学习 (不计入记录)", false, true));
            } else if (st == TimerState::Paused) {
                items.push_back(ModernMenuItem::Item(ID_TRAY_PAUSE_RESUME, L"继续专注"));
                items.push_back(ModernMenuItem::Item(ID_TRAY_ABORT_STUDY, L"提前结束本轮"));
                items.push_back(ModernMenuItem::Item(ID_TRAY_CANCEL_STUDY, L"取消学习 (不计入记录)", false, true));
            } else if (st == TimerState::Breaking) {
                items.push_back(ModernMenuItem::Item(ID_TRAY_ABORT_STUDY, L"结束本次休息"));
            }

            items.push_back(ModernMenuItem::Separator());
            items.push_back(ModernMenuItem::Item(ID_TRAY_MANAGEMENT, L"控制中心"));
            items.push_back(ModernMenuItem::Item(ID_TRAY_CHECK_UPDATE, L"检查更新..."));
            items.push_back(ModernMenuItem::Separator());
            items.push_back(ModernMenuItem::Item(ID_TRAY_EXIT, L"退出言律时钟"));

            int cmd = ModernMenu::Show(hWnd, pt.x, pt.y, items);

            switch (cmd) {
            case ID_TRAY_TOGGLE_CLOCK:
                FloatingClock::Instance().ToggleVisibility();
                break;
            case ID_TRAY_START_STUDY: {
                int x, y;
                FloatingClock::Instance().GetPosition(x, y);
                FloatingClock::Instance().Show();
                QuickStartPopup::Instance().ShowNear(x, y);
                break;
            }
            case ID_TRAY_PAUSE_RESUME:
                if (st == TimerState::Studying) TimerEngine::Instance().Pause();
                else if (st == TimerState::Paused) TimerEngine::Instance().Resume();
                break;
            case ID_TRAY_ABORT_STUDY:
                if (st == TimerState::Breaking) TimerEngine::Instance().SkipBreak();
                else TimerEngine::Instance().Abort();
                break;
            case ID_TRAY_CANCEL_STUDY:
                TimerEngine::Instance().CancelStudy();
                break;
            case ID_TRAY_MANAGEMENT:
                ManagementWindow::Instance().Show();
                break;
            case ID_TRAY_CHECK_UPDATE:
                Updater::CheckForUpdatesAsync(nullptr, false);
                break;
            case ID_TRAY_EXIT:
                PostQuitMessage(0);
                break;
            }
        }
        return 0;
    }
    case WM_CLOSE: {
        DestroyWindow(hWnd);
        return 0;
    }
    case WM_DESTROY: {
        KillTimer(hWnd, TIMER_ID_ENGINE_TICK);
        PostQuitMessage(0);
        return 0;
    }
    }
    return DefWindowProc(hWnd, uMsg, wParam, lParam);
}

} // namespace
} // namespace yanlv

int WINAPI wWinMain(HINSTANCE hInstance, HINSTANCE, LPWSTR, int) {
    // 0. 启用 Per-Monitor DPI v2 感知，避免高分屏模糊
    using SetDpiAwarenessCtxFn = BOOL(WINAPI*)(HANDLE);
    if (HMODULE hUser32 = GetModuleHandleW(L"user32.dll")) {
        auto pSetDpiCtx = reinterpret_cast<SetDpiAwarenessCtxFn>(
            reinterpret_cast<void*>(GetProcAddress(hUser32, "SetProcessDpiAwarenessContext")));
        if (pSetDpiCtx) {
            pSetDpiCtx(reinterpret_cast<HANDLE>(-4)); // DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2
        } else {
            SetProcessDPIAware();
        }
    }

    // 解析命令行参数，支持开发调试模式父进程绑定 (--parent-pid <PID>)
    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    DWORD parentPid = 0;
    if (argv) {
        for (int i = 1; i < argc; ++i) {
            if (std::wcscmp(argv[i], L"--parent-pid") == 0 && i + 1 < argc) {
                parentPid = std::wcstoul(argv[i + 1], nullptr, 10);
            }
        }
        LocalFree(argv);
    }

    // 1. 单实例保证
    HANDLE hMutex = CreateMutexW(nullptr, TRUE, yanlv::SINGLE_INSTANCE_MUTEX);
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        HWND hExisting = FindWindowW(L"YanlvFloatingClockClass", nullptr);
        if (hExisting) {
            ShowWindow(hExisting, SW_SHOW);
            SetForegroundWindow(hExisting);
        }
        if (hMutex) CloseHandle(hMutex);
        return 0;
    }

    // 2. 初始化 COM (用于 Direct2D, WIC, Media Foundation)
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);

    // 3. 初始化数据库
    std::wstring dbPath = yanlv::GetDatabasePath();
    yanlv::Repository::Instance().Initialize(dbPath);

    // 4. 加载用户配置，如已配置跨机同步目录则在启动时自动拉取并合入最新记录
    yanlv::AppConfig config;
    yanlv::Repository::Instance().LoadConfig(config);
    yanlv::g_showRealTimeIdle.store(config.showRealTimeWhenIdle);
    if (!config.syncFolderPath.empty()) {
        yanlv::SyncSummary bootSync;
        yanlv::Repository::Instance().SyncWithFolder(config.syncFolderPath, bootSync);
    }

    // 5. 创建全局消息宿主窗口
    WNDCLASSEXW wcMsg{};
    wcMsg.cbSize = sizeof(WNDCLASSEXW);
    wcMsg.lpfnWndProc = yanlv::MessageWindowProc;
    wcMsg.hInstance = hInstance;
    wcMsg.lpszClassName = yanlv::HIDDEN_MSG_WINDOW_CLASS;
    RegisterClassExW(&wcMsg);

    HWND hMsgWnd = CreateWindowExW(
        0, yanlv::HIDDEN_MSG_WINDOW_CLASS, L"YanlvMessageHost",
        0, 0, 0, 0, 0,
        HWND_MESSAGE, nullptr, hInstance, nullptr
    );

    // 如果指定了父进程 PID (例如由开发启动脚本启动)，监控父进程存活状态。
    // 父进程一旦退出 (比如用户 X 掉控制台窗口)，本程序立即自毁退出
    if (parentPid != 0) {
        HANDLE hParent = OpenProcess(SYNCHRONIZE, FALSE, parentPid);
        if (hParent) {
            std::thread([hParent, hMsgWnd]() {
                WaitForSingleObject(hParent, INFINITE);
                CloseHandle(hParent);
                if (hMsgWnd && IsWindow(hMsgWnd)) {
                    PostMessageW(hMsgWnd, WM_CLOSE, 0, 0);
                }
                Sleep(300);
                ExitProcess(0);
            }).detach();
        }
    }

    // 6. 初始化系统托盘与可配置全局快捷键
    yanlv::TrayIcon::Instance().Initialize(hMsgWnd, yanlv::WM_TRAY_CALLBACK);
    yanlv::RegisterConfiguredHotkeys(hMsgWnd, config);

    // 7. 创建悬浮时钟
    auto& clock = yanlv::FloatingClock::Instance();
    clock.SetPosition(config.clockPosX, config.clockPosY);
    clock.SetAlwaysOnTop(config.alwaysOnTop);
    clock.Create();
    clock.ApplyConfig(config);
    clock.Show();
    clock.UpdateDisplay(config.lastDurationSeconds, yanlv::TimerState::Idle);

    // 8. 连接交互回调
    clock.SetOnQuickStartRequested([&]() {
        int x, y;
        clock.GetPosition(x, y);
        yanlv::QuickStartPopup::Instance().ShowNear(x, y);
    });

    clock.SetOnOpenManagementRequested([&]() {
        yanlv::ManagementWindow::Instance().Show();
    });

    yanlv::ManagementWindow::Instance().SetOnConfigSaved([hMsgWnd](const yanlv::AppConfig& savedCfg) {
        yanlv::g_showRealTimeIdle.store(savedCfg.showRealTimeWhenIdle);
        yanlv::RegisterConfiguredHotkeys(hMsgWnd, savedCfg);
        yanlv::SyncTickTimer(hMsgWnd, yanlv::TimerEngine::Instance().GetState(), savedCfg.showRealTimeWhenIdle);
    });

    // 9. 初始化共享应用控制器
    class WindowsPlatformHost final : public yanlv::IPlatformHost {
    public:
        WindowsPlatformHost(HWND msgWnd, yanlv::FloatingClock& clk)
            : m_msgWnd(msgWnd), m_clock(clk) {}

        void UpdateClockDisplay(int64_t remainingSeconds, yanlv::TimerState state) override {
            m_clock.UpdateDisplay(remainingSeconds, state);
        }
        void UpdateBreakCountdown(int64_t remainingSeconds) override {
            if (yanlv::BreakFullscreen::Instance().IsActive()) {
                yanlv::BreakFullscreen::Instance().UpdateCountdown(remainingSeconds);
            }
        }
        void UpdateTrayTooltip(yanlv::TimerState state, int64_t remainingSeconds) override {
            yanlv::TrayIcon::Instance().UpdateTooltip(
                yanlv::AppController::FormatTrayTooltip(state, remainingSeconds));
        }
        void OnTimerStateChanged(yanlv::TimerState newState) override {
            yanlv::SyncTickTimer(m_msgWnd, newState, yanlv::g_showRealTimeIdle.load());
        }
        void ShowBreakView(const std::wstring& mediaPath, bool videoMuted) override {
            m_clock.Hide();
            yanlv::BreakFullscreen::Instance().ShowBreak(mediaPath, videoMuted);
        }
        void CloseBreakView() override {
            yanlv::BreakFullscreen::Instance().CloseBreak();
        }
        void RequestBreakPromptAsync() override {
            yanlv::TrayIcon::Instance().ShowNotification(
                L"言律时钟 - 专注完成",
                L"本轮专注已达计划时长，请注意休息！"
            );
            PostMessageW(m_msgWnd, yanlv::WM_APP_BREAK_PROMPT, 0, 0);
        }
        void ShowClockAfterBreak(int64_t defaultDurationSeconds) override {
            m_clock.Show();
            m_clock.UpdateDisplay(defaultDurationSeconds, yanlv::TimerState::Idle);
            yanlv::TrayIcon::Instance().ShowNotification(
                L"言律时钟 - 休息结束",
                L"休息时间结束，可以开始下一轮专注了。"
            );
        }
        void OnPomodoroAutoRestarted(int64_t /*categoryId*/, int64_t durationSeconds) override {
            m_clock.Show();
            m_clock.UpdateDisplay(durationSeconds, yanlv::TimerState::Studying);
            yanlv::TrayIcon::Instance().ShowNotification(
                L"言律时钟 - 番茄钟自动连播",
                L"休息已结束，已自动开启下一轮专注！"
            );
        }

    private:
        HWND m_msgWnd;
        yanlv::FloatingClock& m_clock;
    };

    WindowsPlatformHost host(hMsgWnd, clock);
    yanlv::AppController controller;
    controller.Initialize(&host, config);

    // 10. 启动动态频率引擎定时器（活跃期 150ms，待机智能降频）
    int initInterval = yanlv::AppController::RecommendedTickIntervalMs(
        yanlv::TimerEngine::Instance().GetState(), config.showRealTimeWhenIdle);
    yanlv::g_tickIntervalMs.store(initInterval);
    SetTimer(hMsgWnd, yanlv::TIMER_ID_ENGINE_TICK, static_cast<UINT>(initInterval), nullptr);

    // 11. 消息循环
    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0)) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    controller.Shutdown();

    // 13. 程序正常退出前保存时钟坐标，并在配置了同步目录时推送最新快照
    int saveX, saveY;
    clock.GetPosition(saveX, saveY);
    yanlv::Repository::Instance().SaveClockPosition(saveX, saveY, clock.IsAlwaysOnTop());
    yanlv::AppConfig exitCfg;
    if (yanlv::Repository::Instance().LoadConfig(exitCfg) && !exitCfg.syncFolderPath.empty()) {
        yanlv::SyncSummary exitSync;
        yanlv::Repository::Instance().SyncWithFolder(exitCfg.syncFolderPath, exitSync);
    }

    // 14. 资源清理
    UnregisterHotKey(hMsgWnd, yanlv::HOTKEY_TOGGLE_CLOCK);
    UnregisterHotKey(hMsgWnd, yanlv::HOTKEY_TOGGLE_PAUSE);
    yanlv::TrayIcon::Instance().Remove();
    yanlv::Repository::Instance().Close();
    CoUninitialize();

    if (hMutex) {
        CloseHandle(hMutex);
    }

    return 0;
}

int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE hPrevInstance, LPSTR, int nShowCmd) {
    return wWinMain(hInstance, hPrevInstance, GetCommandLineW(), nShowCmd);
}
