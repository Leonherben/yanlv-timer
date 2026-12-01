#pragma once

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <unknwn.h>
#include <cstdint>
#include <dshow.h>
#include <mfapi.h>
#if defined(__has_include) && __has_include(<mfmediaengine.h>)
#define YANLV_HAS_MFMEDIAENGINE 1
#include <mfmediaengine.h>
#else
#define YANLV_HAS_MFMEDIAENGINE 0
#endif
#include <d2d1.h>
#include <d2d1helper.h>
#include <dwrite.h>
#include <wincodec.h>
#include "src/utils/win_raii.h"
#include <string>
#include <vector>

namespace yanlv {

class BreakFullscreen {
public:
    static BreakFullscreen& Instance();

    bool ShowBreak(const std::wstring& mediaPath = L"", bool videoMuted = true);
    void CloseBreak();
    bool IsActive() const { return m_hWnd != nullptr && IsWindowVisible(m_hWnd); }

    void UpdateCountdown(int64_t remainingSeconds);

private:
    BreakFullscreen();
    ~BreakFullscreen();
    BreakFullscreen(const BreakFullscreen&) = delete;
    BreakFullscreen& operator=(const BreakFullscreen&) = delete;

    static LRESULT CALLBACK WndProc(HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam);
    LRESULT HandleMessage(HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam);

    bool CreateFullscreenWindow();
    void ShowSecondaryBlackouts(HMONITOR primaryMonitor);
    void CloseSecondaryBlackouts();
    void Render();
    void ReleaseMediaResources();
    bool LoadImageFile(const std::wstring& filePath);
    bool PlayVideoFile(const std::wstring& filePath, bool isMuted);
    void SetupVideoOverlay();

    HWND m_hWnd = nullptr;
    std::vector<HWND> m_blackoutWindows;
    int m_screenWidth = 1920;
    int m_screenHeight = 1080;

    // Direct2D 渲染资源 (静态图片背景时使用，RAII 管理)
    win_utils::ComPtr<ID2D1HwndRenderTarget> m_renderTarget;
    win_utils::ComPtr<ID2D1Bitmap> m_loadedBitmap;
    win_utils::ComPtr<ID2D1SolidColorBrush> m_brushBlack;
    win_utils::ComPtr<ID2D1SolidColorBrush> m_brushPill;
    win_utils::ComPtr<ID2D1SolidColorBrush> m_brushText;
    win_utils::ComPtr<ID2D1SolidColorBrush> m_brushSkipBtn;
    win_utils::ComPtr<ID2D1SolidColorBrush> m_brushGlow;
    win_utils::ComPtr<IDWriteTextFormat> m_textFormatTime;
    win_utils::ComPtr<IDWriteTextFormat> m_textFormatBtn;

    std::wstring m_countdownText = L"05:00";
    bool m_isHoveringSkip = false;
    D2D1_RECT_F m_skipBtnRect{};

#if YANLV_HAS_MFMEDIAENGINE
    // Media Foundation 硬件加速视频播放
    win_utils::ComPtr<IMFMediaEngine> m_mediaEngine;
    win_utils::ComPtr<IMFMediaEngineNotify> m_mediaNotify;
#endif

    // DirectShow 视频播放 (向下兼容回退)
    win_utils::ComPtr<IGraphBuilder> m_graphBuilder;
    win_utils::ComPtr<IMediaControl> m_mediaControl;
    win_utils::ComPtr<IVideoWindow> m_videoWindow;
    win_utils::ComPtr<IBasicAudio> m_basicAudio;
    win_utils::ComPtr<IMediaSeeking> m_mediaSeeking;
    win_utils::ComPtr<IMediaEventEx> m_mediaEvent;
    bool m_isVideoPlaying = false;

    // 视频全屏悬浮控制覆盖层
    HWND m_hBtnSkipOverlay = nullptr;
    HWND m_hStaticTimeOverlay = nullptr;
    win_utils::GdiFontPtr m_hOverlayFont;
    win_utils::GdiFontPtr m_hOverlayBtnFont;
    win_utils::GdiBrushPtr m_hOverlayBgBrush;
};

} // namespace yanlv
