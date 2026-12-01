#pragma once

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <commctrl.h>
#include "src/core/timer_types.h"
#include "src/utils/win_raii.h"
#include <functional>
#include <vector>
#include <string>

namespace yanlv {

class ManagementWindow {
public:
    static ManagementWindow& Instance();

    bool Create();
    void Show();
    void Hide();
    bool IsVisible() const;

    void RefreshAll();
    void SetOnConfigSaved(std::function<void(const AppConfig&)> cb) { m_onConfigSaved = std::move(cb); }
    int ScalePx(int px) const { return (m_dpi <= 96) ? px : MulDiv(px, m_dpi, 96); }
    HBRUSH GetMediaPathBrush() const { return m_hBrushMediaPath.get(); }
    HFONT GetFont() const { return m_hFont.get(); }
    HFONT GetFontBold() const { return m_hFontBold.get(); }
    HFONT GetFontSub() const { return m_hFontSub.get(); }
    HFONT GetFontSection() const { return m_hFontSection.get(); }
    HFONT GetFontTitle() const { return m_hFontTitle.get(); }
    const std::vector<DailyStatistics>& GetCachedDailyStats() const { return m_cachedDailyStats; }

    // 绘制与状态公开字段（供自定义子窗口过程访问）
    win_utils::GdiFontPtr m_hFont;         // 14px 正文
    win_utils::GdiFontPtr m_hFontBold;     // 14px 粗体
    win_utils::GdiFontPtr m_hFontSub;      // 12px 辅助说明
    win_utils::GdiFontPtr m_hFontSection;  // 16px 分组标题粗体
    win_utils::GdiFontPtr m_hFontTitle;    // 22px 页面标题粗体
    int m_previewOpacity = 85;
    int m_previewFontSize = 22;
    std::string m_previewTextColorHex = "#0F172A";
    bool m_previewShowRealTime = true;
    bool m_isDirty = false;

private:
    ManagementWindow();
    ~ManagementWindow();
    ManagementWindow(const ManagementWindow&) = delete;
    ManagementWindow& operator=(const ManagementWindow&) = delete;

    static LRESULT CALLBACK WndProc(HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam);
    static LRESULT CALLBACK ClockPreviewProc(HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam);
    static LRESULT CALLBACK StatsChartProc(HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam);
    LRESULT HandleMessage(HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam);

    void CreateModernTabs(HWND hWnd);
    void CreateStatsPage(HWND hWnd);
    void CreateRecordsPage(HWND hWnd);
    void CreateSettingsPage(HWND hWnd);
    void SwitchTab(int tabIndex);

    void RefreshStats();
    void RefreshRecords();
    void RefreshSettings();

    void OnChangeRecordCategory();
    void OnDeleteRecord();
    void OnExportData();
    void OnImportMerge();
    void OnAddCategory();
    void OnRenameCategory();
    void OnDeleteCategory();
    void OnBrowseMedia();
    void OnBrowseSyncFolder();
    void OnSyncNow();
    void OnSaveSettings();

    void UpdatePreview();
    void SetDirty(bool dirty);
    void UpdateMediaTooltip();

    HWND m_hWnd = nullptr;

    win_utils::GdiBrushPtr m_hBrushBg;        // #F5F6F8 浅灰背景
    win_utils::GdiBrushPtr m_hBrushCard;      // #FFFFFF 纯白卡片
    win_utils::GdiBrushPtr m_hBrushInput;     // #FFFFFF 输入框背景
    win_utils::GdiBrushPtr m_hBrushAccent;    // #4164DE 皇家蓝强调色
    win_utils::GdiBrushPtr m_hBrushBorder;    // #E2E8F0 边框
    win_utils::GdiBrushPtr m_hBrushCardSub;   // #F1F5F9 辅助浅灰底
    win_utils::GdiBrushPtr m_hBrushMediaPath; // #F8FAFC 媒体路径文本框底
    win_utils::GdiPenPtr m_hPenBorder;

    // 现代顶部切换标签与窗口控制
    HWND m_hBtnTabStats = nullptr;
    HWND m_hBtnTabRecords = nullptr;
    HWND m_hBtnTabSettings = nullptr;
    HWND m_hBtnWinMin = nullptr;
    HWND m_hBtnWinClose = nullptr;
    int m_currentTabIndex = 0;

    // 页容器面板
    HWND m_hPanelStats = nullptr;
    HWND m_hPanelRecords = nullptr;
    HWND m_hPanelSettings = nullptr;

    // 底部全局操作栏控件
    HWND m_hBtnSaveSettings = nullptr;
    HWND m_hStaticDirtyStatus = nullptr;
    HWND m_hBtnCheckUpdate = nullptr;
    HWND m_hBtnOpenDataDir = nullptr;

    // 统计看板控件
    HWND m_hStaticToday = nullptr;
    HWND m_hStaticTotal = nullptr;
    HWND m_hStatsChartWnd = nullptr;
    HWND m_hListCatStats = nullptr;

    // 专注记录控件
    HWND m_hComboFilter = nullptr;
    HWND m_hListRecords = nullptr;
    HWND m_hBtnChangeCat = nullptr;
    HWND m_hBtnDeleteRecord = nullptr;
    HWND m_hBtnExportData = nullptr;
    HWND m_hBtnImportMerge = nullptr;

    // 设置页控件：1. 悬浮时钟与实时预览
    HWND m_hSegIdleMode = nullptr;
    HWND m_hSliderOpacity = nullptr;
    HWND m_hStaticOpacityVal = nullptr;
    HWND m_hComboFontSize = nullptr;
    HWND m_hComboTextColor = nullptr;
    HWND m_hClockPreviewWnd = nullptr;

    // 设置页控件：2. 休息设置与全局快捷键
    HWND m_hSegBreakMode = nullptr;
    HWND m_hComboBreakMinutes = nullptr;
    HWND m_hToggleAutoLoop = nullptr;
    HWND m_hToggleMultiMonitor = nullptr;
    HWND m_hEditHotkeyClock = nullptr;
    HWND m_hEditHotkeyPause = nullptr;
    HWND m_hEditMediaPath = nullptr;
    HWND m_hBtnBrowseMedia = nullptr;
    HWND m_hToggleVideoMuted = nullptr;
    HWND m_hTooltipMedia = nullptr;
    std::wstring m_fullMediaPath;

    // 设置页控件：3. 专注类别与跨机同步目录
    HWND m_hListCategories = nullptr;
    HWND m_hEditNewCat = nullptr;
    HWND m_hBtnAddCat = nullptr;
    HWND m_hBtnRenameCat = nullptr;
    HWND m_hBtnDeleteCat = nullptr;
    HWND m_hEditSyncFolder = nullptr;
    HWND m_hBtnBrowseSync = nullptr;
    HWND m_hBtnSyncNow = nullptr;
    std::wstring m_syncFolderPath;

    int m_dpi = 96;
    bool m_isRefreshingSettings = false;
    std::function<void(const AppConfig&)> m_onConfigSaved;
    std::vector<Category> m_cachedCategories;
    std::vector<StudyRecord> m_cachedRecords;
    std::vector<DailyStatistics> m_cachedDailyStats;
    int64_t m_selectedFilterCategoryId = 0;
    bool m_tooltipRegistered = false;
};

} // namespace yanlv
