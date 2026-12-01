#include "src/core/app_controller.h"
#include "src/core/timer_engine.h"
#include "src/db/repository.h"
#include "src/utils/platform_utils.h"
#include <algorithm>
#include <cstdio>

namespace yanlv {

int AppController::RecommendedTickIntervalMs(TimerState state, bool showRealTimeWhenIdle) {
    switch (state) {
    case TimerState::Studying:
    case TimerState::Breaking:
        return 150;
    case TimerState::Paused:
    case TimerState::BreakPending:
        return 500;
    case TimerState::Idle:
    default:
        return showRealTimeWhenIdle ? 500 : 1000;
    }
}

std::wstring AppController::FormatTrayTooltip(TimerState state, int64_t remainingSeconds) {
    int64_t clamped = remainingSeconds > 0 ? remainingSeconds : 0;
    long long mins = static_cast<long long>(clamped / 60);
    long long secs = static_cast<long long>(clamped % 60);
    char buf[64] = {0};

    switch (state) {
    case TimerState::Studying:
        std::snprintf(buf, sizeof(buf), "言律时钟 - FOCUS (%02lld:%02lld)", mins, secs);
        break;
    case TimerState::Paused:
        std::snprintf(buf, sizeof(buf), "言律时钟 - PAUSE (%02lld:%02lld)", mins, secs);
        break;
    case TimerState::Breaking:
        std::snprintf(buf, sizeof(buf), "言律时钟 - REST (%02lld:%02lld)", mins, secs);
        break;
    case TimerState::BreakPending:
        std::snprintf(buf, sizeof(buf), "言律时钟 - BREAK");
        break;
    case TimerState::Idle:
    default:
        std::snprintf(buf, sizeof(buf), "言律时钟 - IDLE");
        break;
    }
    return utils::Utf8ToWide(buf);
}

void AppController::Initialize(IPlatformHost* host, const AppConfig& initialConfig) {
    auto& engine = TimerEngine::Instance();
    engine.Initialize();
    engine.SetDefaultDuration(initialConfig.lastDurationSeconds);

    if (!host) return;

    engine.SetOnTick([host](int64_t remaining, int64_t /*elapsed*/) {
        TimerState st = TimerEngine::Instance().GetState();
        host->UpdateClockDisplay(remaining, st);
        host->UpdateBreakCountdown(remaining);
        host->UpdateTrayTooltip(st, remaining);
    });

    engine.SetOnStateChange([host](TimerState /*oldState*/, TimerState newState) {
        auto& eng = TimerEngine::Instance();
        int64_t rem = (newState == TimerState::Idle)
            ? eng.GetDefaultDuration()
            : eng.GetRemainingSeconds();
        host->UpdateClockDisplay(rem, newState);
        host->OnTimerStateChanged(newState);

        if (newState == TimerState::Breaking) {
            AppConfig curCfg;
            Repository::Instance().LoadConfig(curCfg);
            host->ShowBreakView(curCfg.customMediaPath, curCfg.videoMuted);
        }
    });

    engine.SetOnBreakPrompt([host]() {
        host->RequestBreakPromptAsync();
    });

    engine.SetOnBreakFinished([host]() {
        auto& eng = TimerEngine::Instance();
        int64_t dur = eng.GetDefaultDuration();
        int64_t catId = eng.GetCurrentCategoryId();
        AppConfig curCfg;
        Repository::Instance().LoadConfig(curCfg);

        host->CloseBreakView();
        if (curCfg.autoLoopPomodoro && dur > 0) {
            host->OnPomodoroAutoRestarted(catId, dur);
            eng.StartStudy(catId, dur);
        } else {
            host->ShowClockAfterBreak(dur);
        }
    });
}

void AppController::Shutdown() {
    auto& engine = TimerEngine::Instance();
    engine.SetOnTick(nullptr);
    engine.SetOnStateChange(nullptr);
    engine.SetOnBreakPrompt(nullptr);
    engine.SetOnBreakFinished(nullptr);
}

} // namespace yanlv
