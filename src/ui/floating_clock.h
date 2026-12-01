#pragma once

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <d2d1.h>
#include <d2d1helper.h>
#include <dwrite.h>
#include "src/core/timer_types.h"
#include "src/utils/win_raii.h"
#include <string>
#include <functional>

namespace yanlv {

class FloatingClock {
public:
    static FloatingClock& Instance();

    bool Create();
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

    HWND GetHwnd() const { return m_hWnd; }

    void SetOnQuickStartRequested(std::function<void()> cb) { m_onQuickStart = cb; }
    void SetOnOpenManagementRequested(std::function<void()> cb) { m_onOpenManagement = cb; }

private:
    FloatingClock();
    ~FloatingClock();
    FloatingClock(const FloatingClock&) = delete;
    FloatingClock& operator=(const FloatingClock&) = delete;

    static LRESULT CALLBACK WndProc(HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam);
    LRESULT HandleMessage(HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam);

    static constexpr UINT_PTR ID_TOPMOST_TIMER = 9001;

    void Render();
    void RecreateBitmapAndTarget(int width, int height);
    void ShowContextMenu(int screenX, int screenY);
    void EnsureTopmost();

    HWND m_hWnd = nullptr;
    int m_width = 188;
    int m_height = 54;
    int m_posX = 120;
    int m_posY = 120;
    bool m_alwaysOnTop = true;

    // 个性化配置状态
    int m_opacityPercent = 85;
    int m_fontSize = 22;
    std::string m_textColorHex = "#0F172A";
    bool m_showRealTimeWhenIdle = true;

    // 绘制资源（RAII 自动管理生命周期）
    win_utils::MemoryDcPtr m_memDC;
    win_utils::GdiBitmapPtr m_hBitmap;
    void* m_bitmapBits = nullptr;
    win_utils::ComPtr<ID2D1DCRenderTarget> m_dcRenderTarget;
    win_utils::ComPtr<IDWriteTextFormat> m_textFormatTime;
    win_utils::ComPtr<IDWriteTextFormat> m_textFormatStatus;

    win_utils::ComPtr<ID2D1SolidColorBrush> m_brushBg;
    win_utils::ComPtr<ID2D1SolidColorBrush> m_brushBorder;
    win_utils::ComPtr<ID2D1SolidColorBrush> m_brushText;
    win_utils::ComPtr<ID2D1SolidColorBrush> m_brushAccent;
    win_utils::ComPtr<ID2D1SolidColorBrush> m_brushDivider;
    D2D1_COLOR_F m_cachedTextColor{0.06f, 0.09f, 0.16f, 1.0f};
    bool m_hasRenderedOnce = false;

    // 当前显示状态
    int64_t m_currentSeconds = 25 * 60;
    TimerState m_currentState = TimerState::Idle;
    std::wstring m_timeString = L"25:00";
    std::wstring m_statusString = L"待开始";

    // 鼠标拖拽与点击判断
    POINT m_dragStartCursor{0, 0};
    POINT m_dragStartWindowPos{0, 0};
    bool m_isDragging = false;

    std::function<void()> m_onQuickStart;
    std::function<void()> m_onOpenManagement;
};

} // namespace yanlv
