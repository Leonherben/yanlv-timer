#pragma once

#include "src/core/timer_types.h"
#include <gtk/gtk.h>
#include <functional>
#include <string>
#include <vector>

namespace yanlv {
namespace linux_ui {

class ManagementWindowGtk {
public:
    static ManagementWindowGtk& Instance();

    void Show();
    void Hide();
    void Destroy();
    void RefreshAll();

    void SetOnCheckUpdateRequested(std::function<void()> cb) { m_onCheckUpdate = std::move(cb); }
    void SetOnOpenDataDirRequested(std::function<void()> cb) { m_onOpenDataDir = std::move(cb); }
    void SetOnConfigSaved(std::function<void(const AppConfig&)> cb) { m_onConfigSaved = std::move(cb); }

private:
    ManagementWindowGtk() = default;
    ~ManagementWindowGtk();
    ManagementWindowGtk(const ManagementWindowGtk&) = delete;
    ManagementWindowGtk& operator=(const ManagementWindowGtk&) = delete;

    void EnsureCreated();
    GtkWidget* BuildStatsPage();
    GtkWidget* BuildRecordsPage();
    GtkWidget* BuildSettingsPage();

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
    void MarkDirty();
    static gboolean OnStatsChartDraw(GtkWidget* widget, cairo_t* cr, gpointer userData);
    static gboolean OnPreviewDraw(GtkWidget* widget, cairo_t* cr, gpointer userData);

    GtkWidget* m_window = nullptr;
    GtkWidget* m_stack = nullptr;

    // 统计页
    GtkWidget* m_lblToday = nullptr;
    GtkWidget* m_lblTotal = nullptr;
    GtkWidget* m_statsChartCanvas = nullptr;
    GtkListStore* m_storeCatStats = nullptr;
    std::vector<DailyStatistics> m_cachedDailyStats;

    // 记录页
    GtkWidget* m_comboFilter = nullptr;
    GtkWidget* m_treeRecords = nullptr;
    GtkListStore* m_storeRecords = nullptr;
    int64_t m_selectedFilterCategoryId = 0;

    // 设置页
    GtkWidget* m_comboIdleMode = nullptr;
    GtkWidget* m_scaleOpacity = nullptr;
    GtkWidget* m_comboFontSize = nullptr;
    GtkWidget* m_comboTextColor = nullptr;
    GtkWidget* m_comboBreakMode = nullptr;
    GtkWidget* m_comboBreakMinutes = nullptr;
    GtkWidget* m_switchAutoLoop = nullptr;
    GtkWidget* m_switchMultiMonitor = nullptr;
    GtkWidget* m_entryHotkeyClock = nullptr;
    GtkWidget* m_entryHotkeyPause = nullptr;
    GtkWidget* m_entryMediaPath = nullptr;
    GtkWidget* m_switchMuted = nullptr;
    GtkWidget* m_treeCategories = nullptr;
    GtkListStore* m_storeCategories = nullptr;
    GtkWidget* m_entryNewCat = nullptr;
    GtkWidget* m_btnRenameCat = nullptr;
    GtkWidget* m_btnDeleteCat = nullptr;
    GtkWidget* m_entrySyncFolder = nullptr;
    GtkWidget* m_lblDirty = nullptr;
    GtkWidget* m_previewCanvas = nullptr;

    std::string m_fullMediaPath;
    std::string m_syncFolderPath;
    bool m_isRefreshingSettings = false;
    bool m_isRefreshingRecords = false;

    std::vector<Category> m_cachedCategories;
    std::vector<StudyRecord> m_cachedRecords;

    std::function<void()> m_onCheckUpdate;
    std::function<void()> m_onOpenDataDir;
    std::function<void(const AppConfig&)> m_onConfigSaved;
};

} // namespace linux_ui
} // namespace yanlv
