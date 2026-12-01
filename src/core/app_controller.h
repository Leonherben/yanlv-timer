#pragma once

#include "src/core/timer_types.h"
#include <cstdint>
#include <string>

namespace yanlv {

/// Platform UI host contract driven by the shared AppController.
class IPlatformHost {
public:
    virtual ~IPlatformHost() = default;

    virtual void UpdateClockDisplay(int64_t remainingSeconds, TimerState state) = 0;
    virtual void UpdateBreakCountdown(int64_t remainingSeconds) = 0;
    virtual void UpdateTrayTooltip(TimerState state, int64_t remainingSeconds) = 0;
    virtual void OnTimerStateChanged(TimerState newState) = 0;
    virtual void ShowBreakView(const std::wstring& mediaPath, bool videoMuted) = 0;
    virtual void CloseBreakView() = 0;
    virtual void RequestBreakPromptAsync() = 0;
    virtual void ShowClockAfterBreak(int64_t defaultDurationSeconds) = 0;
    virtual void OnPomodoroAutoRestarted(int64_t /*categoryId*/, int64_t /*durationSeconds*/) {}
};

/// Shared cross-platform controller wiring TimerEngine, Repository, and IPlatformHost.
class AppController {
public:
    static std::wstring FormatTrayTooltip(TimerState state, int64_t remainingSeconds);
    static int RecommendedTickIntervalMs(TimerState state, bool showRealTimeWhenIdle);

    void Initialize(IPlatformHost* host, const AppConfig& initialConfig);
    void Shutdown();
};

} // namespace yanlv
