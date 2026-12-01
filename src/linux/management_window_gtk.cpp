#include "src/linux/management_window_gtk.h"
#include "src/linux/floating_clock_gtk.h"
#include "src/linux/gtk_utils.h"
#include "src/db/repository.h"
#include <algorithm>
#include <cstdio>
#include <filesystem>

namespace yanlv {
namespace linux_ui {

namespace {
GtkWidget* CreateTreeWithColumns(GtkListStore* store, const std::vector<std::pair<const char*, int>>& cols) {
    GtkWidget* view = gtk_tree_view_new_with_model(GTK_TREE_MODEL(store));
    for (size_t i = 0; i < cols.size(); ++i) {
        GtkCellRenderer* renderer = gtk_cell_renderer_text_new();
        GtkTreeViewColumn* col = gtk_tree_view_column_new_with_attributes(
            cols[i].first, renderer, "text", static_cast<int>(i), nullptr);
        gtk_tree_view_column_set_min_width(col, cols[i].second);
        gtk_tree_view_column_set_expand(col, TRUE);
        gtk_tree_view_append_column(GTK_TREE_VIEW(view), col);
    }
    return view;
}
} // namespace

ManagementWindowGtk& ManagementWindowGtk::Instance() {
    static ManagementWindowGtk instance;
    return instance;
}

ManagementWindowGtk::~ManagementWindowGtk() {
    Destroy();
}

void ManagementWindowGtk::Destroy() {
    if (m_window) {
        gtk_widget_destroy(m_window);
        m_window = nullptr;
    }
}

void ManagementWindowGtk::EnsureCreated() {
    if (m_window) return;

    m_window = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    gtk_window_set_title(GTK_WINDOW(m_window), "言律时钟 - 控制中心");
    gtk_window_set_default_size(GTK_WINDOW(m_window), 820, 660);
    gtk_window_set_position(GTK_WINDOW(m_window), GTK_WIN_POS_CENTER);

    g_signal_connect(m_window, "delete-event", G_CALLBACK(+[](GtkWidget* w, GdkEvent*, gpointer) -> gboolean {
        gtk_widget_hide(w);
        return TRUE;
    }), nullptr);

    GtkWidget* root = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
    gtk_style_context_add_class(gtk_widget_get_style_context(m_window), "yanlv-root");
    gtk_container_set_border_width(GTK_CONTAINER(root), 14);
    gtk_container_add(GTK_CONTAINER(m_window), root);

    // 顶部 Tab 导航
    m_stack = gtk_stack_new();
    gtk_stack_set_transition_type(GTK_STACK(m_stack), GTK_STACK_TRANSITION_TYPE_SLIDE_LEFT_RIGHT);
    gtk_stack_set_transition_duration(GTK_STACK(m_stack), 150);

    GtkWidget* switcher = gtk_stack_switcher_new();
    gtk_stack_switcher_set_stack(GTK_STACK_SWITCHER(switcher), GTK_STACK(m_stack));
    gtk_widget_set_halign(switcher, GTK_ALIGN_CENTER);
    gtk_box_pack_start(GTK_BOX(root), switcher, FALSE, FALSE, 0);

    gtk_stack_add_titled(GTK_STACK(m_stack), BuildStatsPage(), "stats", "学习看板");
    gtk_stack_add_titled(GTK_STACK(m_stack), BuildRecordsPage(), "records", "专注记录");
    gtk_stack_add_titled(GTK_STACK(m_stack), BuildSettingsPage(), "settings", "设置");
    gtk_box_pack_start(GTK_BOX(root), m_stack, TRUE, TRUE, 0);

    // 底部全局操作栏
    GtkWidget* footer = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_box_pack_start(GTK_BOX(root), footer, FALSE, FALSE, 0);

    GtkWidget* btnUpdate = gtk_button_new_with_label("检查新版本");
    g_signal_connect(btnUpdate, "clicked", G_CALLBACK(+[](GtkButton*, gpointer d) {
        auto* self = static_cast<ManagementWindowGtk*>(d);
        if (self->m_onCheckUpdate) self->m_onCheckUpdate();
    }), this);

    GtkWidget* btnDataDir = gtk_button_new_with_label("打开数据目录");
    g_signal_connect(btnDataDir, "clicked", G_CALLBACK(+[](GtkButton*, gpointer d) {
        auto* self = static_cast<ManagementWindowGtk*>(d);
        if (self->m_onOpenDataDir) self->m_onOpenDataDir();
    }), this);

    m_lblDirty = gtk_label_new("✓ 设置已保存");

    GtkWidget* btnSave = gtk_button_new_with_label("保存并应用");
    gtk_style_context_add_class(gtk_widget_get_style_context(btnSave), "suggested-action");
    g_signal_connect(btnSave, "clicked", G_CALLBACK(+[](GtkButton*, gpointer d) {
        static_cast<ManagementWindowGtk*>(d)->OnSaveSettings();
    }), this);

    gtk_box_pack_start(GTK_BOX(footer), btnUpdate, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(footer), btnDataDir, FALSE, FALSE, 0);
    gtk_box_pack_end(GTK_BOX(footer), btnSave, FALSE, FALSE, 0);
    gtk_box_pack_end(GTK_BOX(footer), m_lblDirty, FALSE, FALSE, 8);
}

GtkWidget* ManagementWindowGtk::BuildStatsPage() {
    GtkWidget* page = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
    gtk_container_set_border_width(GTK_CONTAINER(page), 8);

    GtkWidget* cards = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 16);
    gtk_box_pack_start(GTK_BOX(page), cards, FALSE, FALSE, 4);

    auto makeStatCard = [&](const char* title, GtkWidget** outLabel) {
        GtkWidget* card = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
        gtk_style_context_add_class(gtk_widget_get_style_context(card), "yanlv-card");
        GtkWidget* hdr = gtk_label_new(title);
        gtk_style_context_add_class(gtk_widget_get_style_context(hdr), "yanlv-muted");
        gtk_label_set_xalign(GTK_LABEL(hdr), 0.0f);
        *outLabel = gtk_label_new("0秒 (0次)");
        gtk_style_context_add_class(gtk_widget_get_style_context(*outLabel), "yanlv-stat-value");
        gtk_label_set_xalign(GTK_LABEL(*outLabel), 0.0f);
        gtk_box_pack_start(GTK_BOX(card), hdr, FALSE, FALSE, 0);
        gtk_box_pack_start(GTK_BOX(card), *outLabel, FALSE, FALSE, 0);
        gtk_box_pack_start(GTK_BOX(cards), card, TRUE, TRUE, 0);
    };
    makeStatCard("今日专注", &m_lblToday);
    makeStatCard("累计专注", &m_lblTotal);

    GtkWidget* chartCard = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    gtk_style_context_add_class(gtk_widget_get_style_context(chartCard), "yanlv-card");
    GtkWidget* chartHdr = gtk_label_new("近 7 日专注趋势（分钟）");
    gtk_style_context_add_class(gtk_widget_get_style_context(chartHdr), "yanlv-muted");
    gtk_label_set_xalign(GTK_LABEL(chartHdr), 0.0f);
    gtk_box_pack_start(GTK_BOX(chartCard), chartHdr, FALSE, FALSE, 0);

    m_statsChartCanvas = gtk_drawing_area_new();
    gtk_widget_set_size_request(m_statsChartCanvas, -1, 146);
    g_signal_connect(m_statsChartCanvas, "draw", G_CALLBACK(OnStatsChartDraw), this);
    gtk_box_pack_start(GTK_BOX(chartCard), m_statsChartCanvas, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(page), chartCard, FALSE, FALSE, 0);

    m_storeCatStats = gtk_list_store_new(3, G_TYPE_STRING, G_TYPE_STRING, G_TYPE_STRING);
    GtkWidget* tree = CreateTreeWithColumns(m_storeCatStats, {
        {"专注分类", 240}, {"专注时长", 220}, {"完成次数", 140}
    });
    GtkWidget* scroll = gtk_scrolled_window_new(nullptr, nullptr);
    gtk_container_add(GTK_CONTAINER(scroll), tree);
    gtk_box_pack_start(GTK_BOX(page), scroll, TRUE, TRUE, 0);
    g_object_unref(m_storeCatStats);
    return page;
}

GtkWidget* ManagementWindowGtk::BuildRecordsPage() {
    GtkWidget* page = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
    gtk_container_set_border_width(GTK_CONTAINER(page), 8);

    GtkWidget* toolbar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_box_pack_start(GTK_BOX(page), toolbar, FALSE, FALSE, 0);

    gtk_box_pack_start(GTK_BOX(toolbar), gtk_label_new("筛选类别："), FALSE, FALSE, 0);
    m_comboFilter = gtk_combo_box_text_new();
    g_signal_connect(m_comboFilter, "changed", G_CALLBACK(+[](GtkComboBox* cb, gpointer d) {
        auto* self = static_cast<ManagementWindowGtk*>(d);
        if (self->m_isRefreshingRecords) return;
        int idx = gtk_combo_box_get_active(cb);
        if (idx <= 0 || idx > static_cast<int>(self->m_cachedCategories.size())) {
            self->m_selectedFilterCategoryId = 0;
        } else {
            self->m_selectedFilterCategoryId = self->m_cachedCategories[idx - 1].id;
        }
        self->RefreshRecords();
    }), this);
    gtk_box_pack_start(GTK_BOX(toolbar), m_comboFilter, FALSE, FALSE, 0);

    GtkWidget* btnExport = gtk_button_new_with_label("导出 JSON");
    g_signal_connect(btnExport, "clicked", G_CALLBACK(+[](GtkButton*, gpointer d) {
        static_cast<ManagementWindowGtk*>(d)->OnExportData();
    }), this);
    gtk_box_pack_start(GTK_BOX(toolbar), btnExport, FALSE, FALSE, 0);

    GtkWidget* btnImport = gtk_button_new_with_label("导入合并");
    g_signal_connect(btnImport, "clicked", G_CALLBACK(+[](GtkButton*, gpointer d) {
        static_cast<ManagementWindowGtk*>(d)->OnImportMerge();
    }), this);
    gtk_box_pack_start(GTK_BOX(toolbar), btnImport, FALSE, FALSE, 0);

    GtkWidget* btnDelete = gtk_button_new_with_label("删除选定记录");
    gtk_style_context_add_class(gtk_widget_get_style_context(btnDelete), "destructive-action");
    g_signal_connect(btnDelete, "clicked", G_CALLBACK(+[](GtkButton*, gpointer d) {
        static_cast<ManagementWindowGtk*>(d)->OnDeleteRecord();
    }), this);
    gtk_box_pack_end(GTK_BOX(toolbar), btnDelete, FALSE, FALSE, 0);

    GtkWidget* btnChangeCat = gtk_button_new_with_label("修改记录分类");
    g_signal_connect(btnChangeCat, "clicked", G_CALLBACK(+[](GtkButton*, gpointer d) {
        static_cast<ManagementWindowGtk*>(d)->OnChangeRecordCategory();
    }), this);
    gtk_box_pack_end(GTK_BOX(toolbar), btnChangeCat, FALSE, FALSE, 0);

    // 3 visible text columns + hidden record_id int64 column
    m_storeRecords = gtk_list_store_new(4, G_TYPE_STRING, G_TYPE_STRING, G_TYPE_STRING, G_TYPE_INT64);
    m_treeRecords = CreateTreeWithColumns(m_storeRecords, {
        {"完成时间", 220}, {"专注分类", 220}, {"专注时长", 200}
    });
    GtkWidget* scroll = gtk_scrolled_window_new(nullptr, nullptr);
    gtk_container_add(GTK_CONTAINER(scroll), m_treeRecords);
    gtk_box_pack_start(GTK_BOX(page), scroll, TRUE, TRUE, 0);
    g_object_unref(m_storeRecords);
    return page;
}

GtkWidget* ManagementWindowGtk::BuildSettingsPage() {
    GtkWidget* scroll = gtk_scrolled_window_new(nullptr, nullptr);
    GtkWidget* page = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
    gtk_container_set_border_width(GTK_CONTAINER(page), 8);
    gtk_container_add(GTK_CONTAINER(scroll), page);

    auto markDirty = G_CALLBACK(+[](GtkWidget*, gpointer d) {
        static_cast<ManagementWindowGtk*>(d)->MarkDirty();
    });
    auto markDirtyNotify = G_CALLBACK(+[](GObject*, GParamSpec*, gpointer d) {
        static_cast<ManagementWindowGtk*>(d)->MarkDirty();
    });

    // 1. 悬浮时钟设置 + 右侧实时外观预览卡片
    GtkWidget* topRow = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
    gtk_box_pack_start(GTK_BOX(page), topRow, FALSE, FALSE, 0);

    GtkWidget* clockCard = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
    gtk_style_context_add_class(gtk_widget_get_style_context(clockCard), "yanlv-card");
    GtkWidget* lblClockTitle = gtk_label_new("⏱ 悬浮时钟");
    gtk_style_context_add_class(gtk_widget_get_style_context(lblClockTitle), "yanlv-section");
    gtk_label_set_xalign(GTK_LABEL(lblClockTitle), 0.0f);
    gtk_box_pack_start(GTK_BOX(clockCard), lblClockTitle, FALSE, FALSE, 0);

    GtkWidget* gridClock = gtk_grid_new();
    gtk_grid_set_row_spacing(GTK_GRID(gridClock), 8);
    gtk_grid_set_column_spacing(GTK_GRID(gridClock), 12);
    gtk_box_pack_start(GTK_BOX(clockCard), gridClock, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(topRow), clockCard, TRUE, TRUE, 0);

    GtkWidget* previewCard = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    gtk_style_context_add_class(gtk_widget_get_style_context(previewCard), "yanlv-card");
    GtkWidget* lblPreviewTitle = gtk_label_new("外观预览");
    gtk_style_context_add_class(gtk_widget_get_style_context(lblPreviewTitle), "yanlv-muted");
    gtk_label_set_xalign(GTK_LABEL(lblPreviewTitle), 0.0f);
    gtk_box_pack_start(GTK_BOX(previewCard), lblPreviewTitle, FALSE, FALSE, 0);

    m_previewCanvas = gtk_drawing_area_new();
    gtk_widget_set_size_request(m_previewCanvas, 290, 120);
    g_signal_connect(m_previewCanvas, "draw", G_CALLBACK(OnPreviewDraw), this);
    gtk_box_pack_start(GTK_BOX(previewCard), m_previewCanvas, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(topRow), previewCard, FALSE, FALSE, 0);

    m_comboIdleMode = gtk_combo_box_text_new();
    gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(m_comboIdleMode), "当前时间");
    gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(m_comboIdleMode), "计划倒计时");
    g_signal_connect(m_comboIdleMode, "changed", markDirty, this);

    m_scaleOpacity = gtk_scale_new_with_range(GTK_ORIENTATION_HORIZONTAL, 0, 100, 5);
    gtk_widget_set_size_request(m_scaleOpacity, 220, -1);
    g_signal_connect(m_scaleOpacity, "value-changed", markDirty, this);

    m_comboFontSize = gtk_combo_box_text_new();
    gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(m_comboFontSize), "微型 · 18 pt");
    gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(m_comboFontSize), "标准 · 22 pt");
    gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(m_comboFontSize), "醒目 · 26 pt");
    gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(m_comboFontSize), "特大 · 32 pt");
    g_signal_connect(m_comboFontSize, "changed", markDirty, this);

    m_comboTextColor = gtk_combo_box_text_new();
    for (const char* name : {"曜石黑", "晨曦蓝", "初音绿", "活力橙", "优雅紫", "极净白"}) {
        gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(m_comboTextColor), name);
    }
    g_signal_connect(m_comboTextColor, "changed", markDirty, this);

    gtk_grid_attach(GTK_GRID(gridClock), gtk_label_new("待机显示："), 0, 0, 1, 1);
    gtk_grid_attach(GTK_GRID(gridClock), m_comboIdleMode, 1, 0, 1, 1);
    gtk_grid_attach(GTK_GRID(gridClock), gtk_label_new("背景不透明度："), 0, 1, 1, 1);
    gtk_grid_attach(GTK_GRID(gridClock), m_scaleOpacity, 1, 1, 1, 1);
    gtk_grid_attach(GTK_GRID(gridClock), gtk_label_new("时间大小："), 0, 2, 1, 1);
    gtk_grid_attach(GTK_GRID(gridClock), m_comboFontSize, 1, 2, 1, 1);
    gtk_grid_attach(GTK_GRID(gridClock), gtk_label_new("文字颜色："), 0, 3, 1, 1);
    gtk_grid_attach(GTK_GRID(gridClock), m_comboTextColor, 1, 3, 1, 1);

    // 2. 休息、连播、多屏遮罩与全局快捷键卡片
    GtkWidget* breakCard = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
    gtk_style_context_add_class(gtk_widget_get_style_context(breakCard), "yanlv-card");
    GtkWidget* lblBreakTitle = gtk_label_new("☕ 休息、循环与全局热键");
    gtk_style_context_add_class(gtk_widget_get_style_context(lblBreakTitle), "yanlv-section");
    gtk_label_set_xalign(GTK_LABEL(lblBreakTitle), 0.0f);
    gtk_box_pack_start(GTK_BOX(breakCard), lblBreakTitle, FALSE, FALSE, 0);

    GtkWidget* gridBreak = gtk_grid_new();
    gtk_grid_set_row_spacing(GTK_GRID(gridBreak), 8);
    gtk_grid_set_column_spacing(GTK_GRID(gridBreak), 12);
    gtk_box_pack_start(GTK_BOX(breakCard), gridBreak, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(page), breakCard, FALSE, FALSE, 0);

    m_comboBreakMode = gtk_combo_box_text_new();
    gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(m_comboBreakMode), "自动全屏休息");
    gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(m_comboBreakMode), "先提醒我");
    g_signal_connect(m_comboBreakMode, "changed", markDirty, this);

    m_comboBreakMinutes = gtk_combo_box_text_new();
    for (const char* lbl : {"3 分钟", "5 分钟", "10 分钟", "15 分钟", "20 分钟"}) {
        gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(m_comboBreakMinutes), lbl);
    }
    g_signal_connect(m_comboBreakMinutes, "changed", markDirty, this);

    m_switchAutoLoop = gtk_switch_new();
    gtk_widget_set_halign(m_switchAutoLoop, GTK_ALIGN_START);
    g_signal_connect(m_switchAutoLoop, "notify::active", markDirtyNotify, this);

    m_switchMultiMonitor = gtk_switch_new();
    gtk_widget_set_halign(m_switchMultiMonitor, GTK_ALIGN_START);
    g_signal_connect(m_switchMultiMonitor, "notify::active", markDirtyNotify, this);

    m_entryMediaPath = gtk_entry_new();
    gtk_editable_set_editable(GTK_EDITABLE(m_entryMediaPath), FALSE);
    gtk_widget_set_hexpand(m_entryMediaPath, TRUE);
    GtkWidget* btnBrowse = gtk_button_new_with_label("更换文件");
    g_signal_connect(btnBrowse, "clicked", G_CALLBACK(+[](GtkButton*, gpointer d) {
        static_cast<ManagementWindowGtk*>(d)->OnBrowseMedia();
    }), this);

    m_switchMuted = gtk_switch_new();
    gtk_widget_set_halign(m_switchMuted, GTK_ALIGN_START);
    g_signal_connect(m_switchMuted, "notify::active", markDirtyNotify, this);

    m_entryHotkeyClock = gtk_entry_new();
    gtk_entry_set_placeholder_text(GTK_ENTRY(m_entryHotkeyClock), "例如 Ctrl+Alt+Y");
    g_signal_connect(m_entryHotkeyClock, "changed", markDirty, this);

    m_entryHotkeyPause = gtk_entry_new();
    gtk_entry_set_placeholder_text(GTK_ENTRY(m_entryHotkeyPause), "例如 Ctrl+Alt+P");
    g_signal_connect(m_entryHotkeyPause, "changed", markDirty, this);

    gtk_grid_attach(GTK_GRID(gridBreak), gtk_label_new("专注结束后："), 0, 0, 1, 1);
    gtk_grid_attach(GTK_GRID(gridBreak), m_comboBreakMode, 1, 0, 1, 1);
    gtk_grid_attach(GTK_GRID(gridBreak), gtk_label_new("休息时长："), 2, 0, 1, 1);
    gtk_grid_attach(GTK_GRID(gridBreak), m_comboBreakMinutes, 3, 0, 1, 1);

    gtk_grid_attach(GTK_GRID(gridBreak), gtk_label_new("休息背景："), 0, 1, 1, 1);
    gtk_grid_attach(GTK_GRID(gridBreak), m_entryMediaPath, 1, 1, 2, 1);
    gtk_grid_attach(GTK_GRID(gridBreak), btnBrowse, 3, 1, 1, 1);

    gtk_grid_attach(GTK_GRID(gridBreak), gtk_label_new("静音播放："), 0, 2, 1, 1);
    gtk_grid_attach(GTK_GRID(gridBreak), m_switchMuted, 1, 2, 1, 1);
    gtk_grid_attach(GTK_GRID(gridBreak), gtk_label_new("自动连播："), 2, 2, 1, 1);
    gtk_grid_attach(GTK_GRID(gridBreak), m_switchAutoLoop, 3, 2, 1, 1);

    gtk_grid_attach(GTK_GRID(gridBreak), gtk_label_new("多屏遮罩："), 0, 3, 1, 1);
    gtk_grid_attach(GTK_GRID(gridBreak), m_switchMultiMonitor, 1, 3, 1, 1);

    gtk_grid_attach(GTK_GRID(gridBreak), gtk_label_new("显隐热键："), 0, 4, 1, 1);
    gtk_grid_attach(GTK_GRID(gridBreak), m_entryHotkeyClock, 1, 4, 1, 1);
    gtk_grid_attach(GTK_GRID(gridBreak), gtk_label_new("暂停热键："), 2, 4, 1, 1);
    gtk_grid_attach(GTK_GRID(gridBreak), m_entryHotkeyPause, 3, 4, 1, 1);

    // 3. 专注类别管理与跨机同步目录卡片
    GtkWidget* catCard = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
    gtk_style_context_add_class(gtk_widget_get_style_context(catCard), "yanlv-card");
    GtkWidget* lblCatTitle = gtk_label_new("🏷 专注类别与同步目录");
    gtk_style_context_add_class(gtk_widget_get_style_context(lblCatTitle), "yanlv-section");
    gtk_label_set_xalign(GTK_LABEL(lblCatTitle), 0.0f);
    gtk_box_pack_start(GTK_BOX(catCard), lblCatTitle, FALSE, FALSE, 0);

    GtkWidget* catBox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
    gtk_box_pack_start(GTK_BOX(catCard), catBox, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(page), catCard, TRUE, TRUE, 0);

    m_storeCategories = gtk_list_store_new(2, G_TYPE_STRING, G_TYPE_INT64);
    m_treeCategories = CreateTreeWithColumns(m_storeCategories, {{"类别名称", 220}});
    gtk_widget_set_size_request(m_treeCategories, 260, 140);
    GtkWidget* catScroll = gtk_scrolled_window_new(nullptr, nullptr);
    gtk_container_add(GTK_CONTAINER(catScroll), m_treeCategories);
    gtk_box_pack_start(GTK_BOX(catBox), catScroll, TRUE, TRUE, 0);
    g_object_unref(m_storeCategories);

    GtkTreeSelection* catSel = gtk_tree_view_get_selection(GTK_TREE_VIEW(m_treeCategories));
    g_signal_connect(catSel, "changed", G_CALLBACK(+[](GtkTreeSelection* sel, gpointer d) {
        auto* self = static_cast<ManagementWindowGtk*>(d);
        GtkTreeModel* model = nullptr;
        GtkTreeIter iter{};
        if (gtk_tree_selection_get_selected(sel, &model, &iter)) {
            gchar* name = nullptr;
            int64_t id = 0;
            gtk_tree_model_get(model, &iter, 0, &name, 1, &id, -1);
            bool editable = (id > 1);
            gtk_entry_set_text(GTK_ENTRY(self->m_entryNewCat), (editable && name) ? name : "");
            gtk_widget_set_sensitive(self->m_btnRenameCat, editable ? TRUE : FALSE);
            gtk_widget_set_sensitive(self->m_btnDeleteCat, editable ? TRUE : FALSE);
            if (name) g_free(name);
        }
    }), this);

    GtkWidget* catControls = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    gtk_box_pack_start(GTK_BOX(catBox), catControls, FALSE, FALSE, 0);
    m_entryNewCat = gtk_entry_new();
    gtk_entry_set_placeholder_text(GTK_ENTRY(m_entryNewCat), "输入新类别名称");
    GtkWidget* btnAddCat = gtk_button_new_with_label("添加类别");
    m_btnRenameCat = gtk_button_new_with_label("重命名");
    m_btnDeleteCat = gtk_button_new_with_label("删除类别");
    gtk_style_context_add_class(gtk_widget_get_style_context(m_btnDeleteCat), "destructive-action");

    g_signal_connect(btnAddCat, "clicked", G_CALLBACK(+[](GtkButton*, gpointer d) {
        static_cast<ManagementWindowGtk*>(d)->OnAddCategory();
    }), this);
    g_signal_connect(m_btnRenameCat, "clicked", G_CALLBACK(+[](GtkButton*, gpointer d) {
        static_cast<ManagementWindowGtk*>(d)->OnRenameCategory();
    }), this);
    g_signal_connect(m_btnDeleteCat, "clicked", G_CALLBACK(+[](GtkButton*, gpointer d) {
        static_cast<ManagementWindowGtk*>(d)->OnDeleteCategory();
    }), this);

    gtk_box_pack_start(GTK_BOX(catControls), m_entryNewCat, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(catControls), btnAddCat, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(catControls), m_btnRenameCat, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(catControls), m_btnDeleteCat, FALSE, FALSE, 0);

    GtkWidget* syncBox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_box_pack_start(GTK_BOX(catCard), syncBox, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(syncBox), gtk_label_new("跨机同步目录："), FALSE, FALSE, 0);
    m_entrySyncFolder = gtk_entry_new();
    gtk_editable_set_editable(GTK_EDITABLE(m_entrySyncFolder), FALSE);
    gtk_widget_set_hexpand(m_entrySyncFolder, TRUE);
    gtk_box_pack_start(GTK_BOX(syncBox), m_entrySyncFolder, TRUE, TRUE, 0);

    GtkWidget* btnBrowseSync = gtk_button_new_with_label("选择");
    g_signal_connect(btnBrowseSync, "clicked", G_CALLBACK(+[](GtkButton*, gpointer d) {
        static_cast<ManagementWindowGtk*>(d)->OnBrowseSyncFolder();
    }), this);
    gtk_box_pack_start(GTK_BOX(syncBox), btnBrowseSync, FALSE, FALSE, 0);

    GtkWidget* btnSyncNow = gtk_button_new_with_label("立即同步");
    g_signal_connect(btnSyncNow, "clicked", G_CALLBACK(+[](GtkButton*, gpointer d) {
        static_cast<ManagementWindowGtk*>(d)->OnSyncNow();
    }), this);
    gtk_box_pack_start(GTK_BOX(syncBox), btnSyncNow, FALSE, FALSE, 0);

    return scroll;
}

void ManagementWindowGtk::Show() {
    EnsureCreated();
    RefreshAll();
    gtk_widget_show_all(m_window);
    gtk_window_present(GTK_WINDOW(m_window));
}

void ManagementWindowGtk::Hide() {
    if (m_window) gtk_widget_hide(m_window);
}

void ManagementWindowGtk::RefreshAll() {
    if (!m_window) return;
    RefreshStats();
    RefreshRecords();
    RefreshSettings();
}

void ManagementWindowGtk::RefreshStats() {
    StudyStatistics stats = Repository::Instance().GetOverallStatistics();
    auto catStats = Repository::Instance().GetCategoryStatistics();
    m_cachedDailyStats = Repository::Instance().GetDailyStatistics(7);
    if (m_statsChartCanvas) {
        gtk_widget_queue_draw(m_statsChartCanvas);
    }

    std::string todayStr = "今日专注：" + FormatDurationUtf8(stats.todayDurationSeconds)
                         + " (" + std::to_string(stats.todayCount) + "次)";
    std::string totalStr = "累计总计：" + FormatDurationUtf8(stats.totalDurationSeconds)
                         + " (" + std::to_string(stats.totalCount) + "次)";
    gtk_label_set_text(GTK_LABEL(m_lblToday), todayStr.c_str());
    gtk_label_set_text(GTK_LABEL(m_lblTotal), totalStr.c_str());

    gtk_list_store_clear(m_storeCatStats);
    for (const auto& cs : catStats) {
        GtkTreeIter iter{};
        gtk_list_store_append(m_storeCatStats, &iter);
        gtk_list_store_set(
            m_storeCatStats, &iter,
            0, utils::WideToUtf8(cs.categoryName).c_str(),
            1, FormatDurationUtf8(cs.totalDurationSeconds).c_str(),
            2, (std::to_string(cs.totalCount) + " 次").c_str(),
            -1
        );
    }
}

void ManagementWindowGtk::RefreshRecords() {
    m_isRefreshingRecords = true;
    m_cachedCategories = Repository::Instance().GetAllCategories();

    gtk_combo_box_text_remove_all(GTK_COMBO_BOX_TEXT(m_comboFilter));
    gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(m_comboFilter), "全部类别");

    int filterSel = 0;
    for (size_t i = 0; i < m_cachedCategories.size(); ++i) {
        gtk_combo_box_text_append_text(
            GTK_COMBO_BOX_TEXT(m_comboFilter),
            utils::WideToUtf8(m_cachedCategories[i].name).c_str()
        );
        if (m_cachedCategories[i].id == m_selectedFilterCategoryId) {
            filterSel = static_cast<int>(i + 1);
        }
    }
    if (filterSel == 0) m_selectedFilterCategoryId = 0;
    gtk_combo_box_set_active(GTK_COMBO_BOX(m_comboFilter), filterSel);
    m_isRefreshingRecords = false;

    m_cachedRecords = Repository::Instance().GetRecords(m_selectedFilterCategoryId);
    gtk_list_store_clear(m_storeRecords);
    for (const auto& rec : m_cachedRecords) {
        GtkTreeIter iter{};
        gtk_list_store_append(m_storeRecords, &iter);
        gtk_list_store_set(
            m_storeRecords, &iter,
            0, FormatTimestampUtf8(rec.endTime).c_str(),
            1, utils::WideToUtf8(rec.categoryName).c_str(),
            2, FormatDurationUtf8(rec.actualDuration).c_str(),
            3, static_cast<gint64>(rec.id),
            -1
        );
    }
}

void ManagementWindowGtk::RefreshSettings() {
    m_isRefreshingSettings = true;
    AppConfig config;
    Repository::Instance().LoadConfig(config);

    gtk_combo_box_set_active(GTK_COMBO_BOX(m_comboIdleMode), config.showRealTimeWhenIdle ? 0 : 1);
    gtk_range_set_value(GTK_RANGE(m_scaleOpacity), std::clamp(config.clockOpacityPercent, 0, 100));

    int fontSel = 1;
    if (config.clockFontSize <= 18) fontSel = 0;
    else if (config.clockFontSize <= 22) fontSel = 1;
    else if (config.clockFontSize <= 26) fontSel = 2;
    else fontSel = 3;
    gtk_combo_box_set_active(GTK_COMBO_BOX(m_comboFontSize), fontSel);

    int colorSel = 0;
    if (config.clockTextColor == "#2563EB") colorSel = 1;
    else if (config.clockTextColor == "#39C5BB") colorSel = 2;
    else if (config.clockTextColor == "#EA580C") colorSel = 3;
    else if (config.clockTextColor == "#7C3AED") colorSel = 4;
    else if (config.clockTextColor == "#FFFFFF") colorSel = 5;
    gtk_combo_box_set_active(GTK_COMBO_BOX(m_comboTextColor), colorSel);

    gtk_combo_box_set_active(GTK_COMBO_BOX(m_comboBreakMode), config.breakMode == BreakMode::Auto ? 0 : 1);

    int breakMins = config.breakDurationSeconds / 60;
    int breakIdx = 1;
    if (breakMins <= 3) breakIdx = 0;
    else if (breakMins <= 5) breakIdx = 1;
    else if (breakMins <= 10) breakIdx = 2;
    else if (breakMins <= 15) breakIdx = 3;
    else breakIdx = 4;
    gtk_combo_box_set_active(GTK_COMBO_BOX(m_comboBreakMinutes), breakIdx);

    gtk_switch_set_active(GTK_SWITCH(m_switchAutoLoop), config.autoLoopPomodoro ? TRUE : FALSE);
    gtk_switch_set_active(GTK_SWITCH(m_switchMultiMonitor), config.multiMonitorBreak ? TRUE : FALSE);
    gtk_entry_set_text(GTK_ENTRY(m_entryHotkeyClock), config.hotkeyToggleClock.c_str());
    gtk_entry_set_text(GTK_ENTRY(m_entryHotkeyPause), config.hotkeyTogglePause.c_str());

    m_syncFolderPath = utils::WideToUtf8(config.syncFolderPath);
    gtk_entry_set_text(GTK_ENTRY(m_entrySyncFolder),
                       m_syncFolderPath.empty() ? "(未启用，仅本地保存)" : m_syncFolderPath.c_str());

    m_fullMediaPath = utils::WideToUtf8(config.customMediaPath);
    if (!m_fullMediaPath.empty()) {
        std::string fname = std::filesystem::path(m_fullMediaPath).filename().string();
        gtk_entry_set_text(GTK_ENTRY(m_entryMediaPath), fname.c_str());
    } else {
        gtk_entry_set_text(GTK_ENTRY(m_entryMediaPath), "默认内置休息壁纸 (default_relax.jpg)");
    }

    gtk_switch_set_active(GTK_SWITCH(m_switchMuted), config.videoMuted ? TRUE : FALSE);

    m_cachedCategories = Repository::Instance().GetAllCategories();
    gtk_list_store_clear(m_storeCategories);
    for (const auto& cat : m_cachedCategories) {
        GtkTreeIter iter{};
        gtk_list_store_append(m_storeCategories, &iter);
        gtk_list_store_set(
            m_storeCategories, &iter,
            0, utils::WideToUtf8(cat.name).c_str(),
            1, static_cast<gint64>(cat.id),
            -1
        );
    }
    gtk_entry_set_text(GTK_ENTRY(m_entryNewCat), "");
    gtk_widget_set_sensitive(m_btnRenameCat, FALSE);
    gtk_widget_set_sensitive(m_btnDeleteCat, FALSE);

    if (m_lblDirty) gtk_label_set_text(GTK_LABEL(m_lblDirty), "✓ 设置已保存");
    m_isRefreshingSettings = false;
    if (m_previewCanvas) gtk_widget_queue_draw(m_previewCanvas);
}

void ManagementWindowGtk::OnChangeRecordCategory() {
    GtkTreeSelection* sel = gtk_tree_view_get_selection(GTK_TREE_VIEW(m_treeRecords));
    GtkTreeModel* model = nullptr;
    GtkTreeIter iter{};
    if (!gtk_tree_selection_get_selected(sel, &model, &iter)) {
        ShowMessageBox(GTK_WINDOW(m_window), GTK_MESSAGE_INFO, GTK_BUTTONS_OK,
                       "提示", "请先在列表中选中一条专注记录！");
        return;
    }

    if (m_cachedCategories.size() <= 1) return;

    gint64 recordId = 0;
    gtk_tree_model_get(model, &iter, 3, &recordId, -1);

    int64_t currentCatId = 1;
    for (const auto& rec : m_cachedRecords) {
        if (rec.id == recordId) {
            currentCatId = rec.categoryId;
            break;
        }
    }

    size_t nextIdx = 0;
    for (size_t i = 0; i < m_cachedCategories.size(); ++i) {
        if (m_cachedCategories[i].id == currentCatId) {
            nextIdx = (i + 1) % m_cachedCategories.size();
            break;
        }
    }

    if (Repository::Instance().UpdateRecordCategory(recordId, m_cachedCategories[nextIdx].id)) {
        RefreshRecords();
        RefreshStats();
    }
}

void ManagementWindowGtk::OnDeleteRecord() {
    GtkTreeSelection* sel = gtk_tree_view_get_selection(GTK_TREE_VIEW(m_treeRecords));
    GtkTreeModel* model = nullptr;
    GtkTreeIter iter{};
    if (!gtk_tree_selection_get_selected(sel, &model, &iter)) {
        ShowMessageBox(GTK_WINDOW(m_window), GTK_MESSAGE_INFO, GTK_BUTTONS_OK,
                       "提示", "请先在列表中选中一条要删除的记录！");
        return;
    }

    gint64 recordId = 0;
    gtk_tree_model_get(model, &iter, 3, &recordId, -1);

    GtkWidget* dlg = gtk_message_dialog_new(
        GTK_WINDOW(m_window), GTK_DIALOG_MODAL, GTK_MESSAGE_QUESTION, GTK_BUTTONS_YES_NO,
        "确认删除");
    gtk_message_dialog_format_secondary_text(
        GTK_MESSAGE_DIALOG(dlg), "确定要删除这条专注记录吗？此操作无法撤销。");
    int res = gtk_dialog_run(GTK_DIALOG(dlg));
    gtk_widget_destroy(dlg);

    if (res == GTK_RESPONSE_YES && Repository::Instance().DeleteRecord(recordId)) {
        RefreshRecords();
        RefreshStats();
    }
}

void ManagementWindowGtk::OnExportData() {
    GtkWidget* dlg = gtk_file_chooser_dialog_new(
        "导出专注记录与分类数据 (JSON)",
        GTK_WINDOW(m_window),
        GTK_FILE_CHOOSER_ACTION_SAVE,
        "取消", GTK_RESPONSE_CANCEL,
        "导出", GTK_RESPONSE_ACCEPT,
        nullptr
    );
    gtk_file_chooser_set_do_overwrite_confirmation(GTK_FILE_CHOOSER(dlg), TRUE);
    gtk_file_chooser_set_current_name(GTK_FILE_CHOOSER(dlg), "yanlv_records.json");

    GtkFileFilter* filter = gtk_file_filter_new();
    gtk_file_filter_set_name(filter, "JSON 备份文件 (*.json)");
    gtk_file_filter_add_pattern(filter, "*.json");
    gtk_file_chooser_add_filter(GTK_FILE_CHOOSER(dlg), filter);

    std::string chosenPath;
    if (gtk_dialog_run(GTK_DIALOG(dlg)) == GTK_RESPONSE_ACCEPT) {
        char* fname = gtk_file_chooser_get_filename(GTK_FILE_CHOOSER(dlg));
        if (fname) {
            chosenPath = fname;
            g_free(fname);
        }
    }
    gtk_widget_destroy(dlg);
    if (chosenPath.empty()) return;

    if (Repository::Instance().ExportRecordsToJson(utils::Utf8ToWide(chosenPath))) {
        ShowMessageBox(GTK_WINDOW(m_window), GTK_MESSAGE_INFO, GTK_BUTTONS_OK,
                       "导出成功", "已成功导出专注记录与分类数据到 JSON 文件！");
    } else {
        ShowMessageBox(GTK_WINDOW(m_window), GTK_MESSAGE_ERROR, GTK_BUTTONS_OK,
                       "导出失败", "无法写入目标 JSON 文件，请检查目录权限。");
    }
}

void ManagementWindowGtk::OnImportMerge() {
    GtkWidget* dlg = gtk_file_chooser_dialog_new(
        "导入并合并专注记录 (JSON / SQLite DB)",
        GTK_WINDOW(m_window),
        GTK_FILE_CHOOSER_ACTION_OPEN,
        "取消", GTK_RESPONSE_CANCEL,
        "导入合并", GTK_RESPONSE_ACCEPT,
        nullptr
    );

    GtkFileFilter* filterAllSupported = gtk_file_filter_new();
    gtk_file_filter_set_name(filterAllSupported, "支持的数据文件 (*.json, *.db, *.sqlite)");
    gtk_file_filter_add_pattern(filterAllSupported, "*.json");
    gtk_file_filter_add_pattern(filterAllSupported, "*.db");
    gtk_file_filter_add_pattern(filterAllSupported, "*.sqlite");
    gtk_file_chooser_add_filter(GTK_FILE_CHOOSER(dlg), filterAllSupported);

    GtkFileFilter* filterAny = gtk_file_filter_new();
    gtk_file_filter_set_name(filterAny, "所有文件");
    gtk_file_filter_add_pattern(filterAny, "*");
    gtk_file_chooser_add_filter(GTK_FILE_CHOOSER(dlg), filterAny);

    std::string chosenPath;
    if (gtk_dialog_run(GTK_DIALOG(dlg)) == GTK_RESPONSE_ACCEPT) {
        char* fname = gtk_file_chooser_get_filename(GTK_FILE_CHOOSER(dlg));
        if (fname) {
            chosenPath = fname;
            g_free(fname);
        }
    }
    gtk_widget_destroy(dlg);
    if (chosenPath.empty()) return;

    SyncSummary summary;
    if (Repository::Instance().ImportAndMergeFromFile(utils::Utf8ToWide(chosenPath), summary)) {
        RefreshAll();
        std::ostringstream msg;
        msg << "导入与合并完成：\n\n"
            << "• 新增专注分类：" << summary.categoriesAdded << " 个\n"
            << "• 合并导入记录：" << summary.recordsAdded << " 条\n"
            << "• 自动去重跳过：" << summary.recordsSkipped << " 条";
        ShowMessageBox(GTK_WINDOW(m_window), GTK_MESSAGE_INFO, GTK_BUTTONS_OK,
                       "导入合并成功", msg.str());
    } else {
        ShowMessageBox(GTK_WINDOW(m_window), GTK_MESSAGE_ERROR, GTK_BUTTONS_OK,
                       "导入失败", "不支持的文件格式或文件已损坏。");
    }
}

void ManagementWindowGtk::OnAddCategory() {
    std::string raw = gtk_entry_get_text(GTK_ENTRY(m_entryNewCat));
    size_t first = raw.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) {
        ShowMessageBox(GTK_WINDOW(m_window), GTK_MESSAGE_WARNING, GTK_BUTTONS_OK,
                       "提示", "请输入类别名称！");
        return;
    }
    size_t last = raw.find_last_not_of(" \t\r\n");
    std::wstring name = utils::Utf8ToWide(raw.substr(first, last - first + 1));

    if (Repository::Instance().AddCategory(name) > 0) {
        RefreshSettings();
        RefreshStats();
        RefreshRecords();
    } else {
        ShowMessageBox(GTK_WINDOW(m_window), GTK_MESSAGE_ERROR, GTK_BUTTONS_OK,
                       "错误", "添加失败，类别名称已存在！");
    }
}

void ManagementWindowGtk::OnRenameCategory() {
    GtkTreeSelection* sel = gtk_tree_view_get_selection(GTK_TREE_VIEW(m_treeCategories));
    GtkTreeModel* model = nullptr;
    GtkTreeIter iter{};
    if (!gtk_tree_selection_get_selected(sel, &model, &iter)) return;

    gint64 catId = 0;
    gtk_tree_model_get(model, &iter, 1, &catId, -1);
    if (catId <= 1) return;

    std::string raw = gtk_entry_get_text(GTK_ENTRY(m_entryNewCat));
    size_t first = raw.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) {
        ShowMessageBox(GTK_WINDOW(m_window), GTK_MESSAGE_WARNING, GTK_BUTTONS_OK,
                       "提示", "请在输入框中填入新的类别名称！");
        return;
    }
    size_t last = raw.find_last_not_of(" \t\r\n");
    std::wstring newName = utils::Utf8ToWide(raw.substr(first, last - first + 1));

    if (Repository::Instance().UpdateCategoryName(catId, newName)) {
        RefreshSettings();
        RefreshStats();
        RefreshRecords();
    } else {
        ShowMessageBox(GTK_WINDOW(m_window), GTK_MESSAGE_ERROR, GTK_BUTTONS_OK,
                       "错误", "重命名失败，名称可能重复！");
    }
}

void ManagementWindowGtk::OnDeleteCategory() {
    GtkTreeSelection* sel = gtk_tree_view_get_selection(GTK_TREE_VIEW(m_treeCategories));
    GtkTreeModel* model = nullptr;
    GtkTreeIter iter{};
    if (!gtk_tree_selection_get_selected(sel, &model, &iter)) return;

    gchar* name = nullptr;
    gint64 catId = 0;
    gtk_tree_model_get(model, &iter, 0, &name, 1, &catId, -1);
    std::string catName = name ? name : "";
    if (name) g_free(name);
    if (catId <= 1) return;

    GtkWidget* dlg = gtk_message_dialog_new(
        GTK_WINDOW(m_window), GTK_DIALOG_MODAL, GTK_MESSAGE_QUESTION, GTK_BUTTONS_YES_NO,
        "确认删除类别【%s】吗？", catName.c_str());
    gtk_message_dialog_format_secondary_text(
        GTK_MESSAGE_DIALOG(dlg),
        "数据安全保证：\n该类别下的所有历史专注记录将完整保留并自动转入“未分类”，总专注时长与统计看板不受任何影响。");
    int res = gtk_dialog_run(GTK_DIALOG(dlg));
    gtk_widget_destroy(dlg);

    if (res == GTK_RESPONSE_YES && Repository::Instance().DeleteCategory(catId)) {
        RefreshSettings();
        RefreshStats();
        RefreshRecords();
    }
}

void ManagementWindowGtk::OnBrowseMedia() {
    GtkWidget* dlg = gtk_file_chooser_dialog_new(
        "选择休息背景图片或视频",
        GTK_WINDOW(m_window),
        GTK_FILE_CHOOSER_ACTION_OPEN,
        "取消", GTK_RESPONSE_CANCEL,
        "选择", GTK_RESPONSE_ACCEPT,
        nullptr
    );
    GtkFileFilter* filter = gtk_file_filter_new();
    gtk_file_filter_set_name(filter, "图片与视频文件");
    for (const char* pat : {"*.mp4", "*.mkv", "*.avi", "*.mov", "*.webm", "*.wmv", "*.m4v",
                            "*.jpg", "*.jpeg", "*.png", "*.bmp", "*.webp"}) {
        gtk_file_filter_add_pattern(filter, pat);
    }
    gtk_file_chooser_add_filter(GTK_FILE_CHOOSER(dlg), filter);

    if (gtk_dialog_run(GTK_DIALOG(dlg)) == GTK_RESPONSE_ACCEPT) {
        gchar* filename = gtk_file_chooser_get_filename(GTK_FILE_CHOOSER(dlg));
        if (filename) {
            m_fullMediaPath = filename;
            g_free(filename);
            std::string base = std::filesystem::path(m_fullMediaPath).filename().string();
            gtk_entry_set_text(GTK_ENTRY(m_entryMediaPath), base.c_str());
            if (m_lblDirty) gtk_label_set_text(GTK_LABEL(m_lblDirty), "● 有未保存的修改");
        }
    }
    gtk_widget_destroy(dlg);
}

void ManagementWindowGtk::OnBrowseSyncFolder() {
    GtkWidget* dlg = gtk_file_chooser_dialog_new(
        "选择跨设备自动同步目录 (例如 Syncthing / Nextcloud 目录)",
        GTK_WINDOW(m_window),
        GTK_FILE_CHOOSER_ACTION_SELECT_FOLDER,
        "取消", GTK_RESPONSE_CANCEL,
        "选择", GTK_RESPONSE_ACCEPT,
        nullptr
    );

    if (!m_syncFolderPath.empty()) {
        gtk_file_chooser_set_filename(GTK_FILE_CHOOSER(dlg), m_syncFolderPath.c_str());
    }

    if (gtk_dialog_run(GTK_DIALOG(dlg)) == GTK_RESPONSE_ACCEPT) {
        gchar* folder = gtk_file_chooser_get_filename(GTK_FILE_CHOOSER(dlg));
        if (folder) {
            m_syncFolderPath = folder;
            g_free(folder);
            gtk_entry_set_text(GTK_ENTRY(m_entrySyncFolder), m_syncFolderPath.c_str());
            if (m_lblDirty) gtk_label_set_text(GTK_LABEL(m_lblDirty), "● 有未保存的修改");
        }
    }
    gtk_widget_destroy(dlg);
}

void ManagementWindowGtk::OnSyncNow() {
    if (m_syncFolderPath.empty()) {
        ShowMessageBox(GTK_WINDOW(m_window), GTK_MESSAGE_INFO, GTK_BUTTONS_OK,
                       "提示", "请先点击“选择”按钮设置跨机同步目录！");
        return;
    }

    SyncSummary summary;
    if (Repository::Instance().SyncWithFolder(utils::Utf8ToWide(m_syncFolderPath), summary)) {
        RefreshAll();
        std::ostringstream msg;
        msg << "同步目录互相同步完成：\n\n"
            << "• 新增专注分类：" << summary.categoriesAdded << " 个\n"
            << "• 合并远程记录：" << summary.recordsAdded << " 条\n"
            << "• 自动去重跳过：" << summary.recordsSkipped << " 条\n"
            << "• 已导出本机最新快照";
        ShowMessageBox(GTK_WINDOW(m_window), GTK_MESSAGE_INFO, GTK_BUTTONS_OK,
                       "同步成功", msg.str());
    } else {
        ShowMessageBox(GTK_WINDOW(m_window), GTK_MESSAGE_ERROR, GTK_BUTTONS_OK,
                       "同步失败", "无法访问同步目录，请检查目录是否存在且有读写权限。");
    }
}

void ManagementWindowGtk::MarkDirty() {
    if (!m_isRefreshingSettings) {
        if (m_lblDirty) {
            gtk_label_set_text(GTK_LABEL(m_lblDirty), "● 有未保存的修改");
        }
        if (m_previewCanvas) {
            gtk_widget_queue_draw(m_previewCanvas);
        }
    }
}

gboolean ManagementWindowGtk::OnStatsChartDraw(GtkWidget* widget, cairo_t* cr, gpointer userData) {
    auto* self = static_cast<ManagementWindowGtk*>(userData);
    GtkAllocation alloc{};
    gtk_widget_get_allocation(widget, &alloc);
    const double w = static_cast<double>(alloc.width);
    const double h = static_cast<double>(alloc.height);
    if (w <= 20.0 || h <= 20.0) return FALSE;

    CairoRoundedRect(cr, 0.5, 0.5, w - 1.0, h - 1.0, 10.0);
    cairo_set_source_rgb(cr, 0.973, 0.980, 0.988); // #F8FAFC
    cairo_fill_preserve(cr);
    cairo_set_source_rgb(cr, 0.886, 0.910, 0.941); // #E2E8F0
    cairo_set_line_width(cr, 1.0);
    cairo_stroke(cr);

    const auto& daily = self->m_cachedDailyStats;
    const double leftPad = 18.0;
    const double rightPad = 18.0;
    const double topPad = 24.0;
    const double bottomPad = 24.0;
    const double chartW = w - leftPad - rightPad;
    const double chartH = h - topPad - bottomPad;
    const double baseLineY = topPad + chartH;

    // 水平参照辅助线
    cairo_set_line_width(cr, 1.0);
    for (int g = 0; g <= 2; ++g) {
        double gy = topPad + chartH * (static_cast<double>(g) / 2.0);
        cairo_set_source_rgb(cr, 0.886, 0.910, 0.941);
        cairo_move_to(cr, leftPad, gy);
        cairo_line_to(cr, w - rightPad, gy);
        cairo_stroke(cr);
    }

    int64_t maxSec = 60;
    for (const auto& d : daily) {
        if (d.totalDurationSeconds > maxSec) maxSec = d.totalDurationSeconds;
    }

    PangoFontPtr labelFont(pango_font_description_new());
    pango_font_description_set_family(labelFont.get(), "Sans");
    pango_font_description_set_absolute_size(labelFont.get(), 10.5 * PANGO_SCALE);

    PangoFontPtr valFont(pango_font_description_new());
    pango_font_description_set_family(valFont.get(), "Sans");
    pango_font_description_set_weight(valFont.get(), PANGO_WEIGHT_BOLD);
    pango_font_description_set_absolute_size(valFont.get(), 10.0 * PANGO_SCALE);

    const size_t n = daily.empty() ? 7 : daily.size();
    const double slotW = chartW / static_cast<double>(n);
    const double barW = std::clamp(slotW * 0.42, 16.0, 36.0);

    for (size_t i = 0; i < daily.size(); ++i) {
        const auto& d = daily[i];
        const double cx = leftPad + slotW * (static_cast<double>(i) + 0.5);
        const double ratio = static_cast<double>(d.totalDurationSeconds) / static_cast<double>(maxSec);
        const double barH = (d.totalDurationSeconds > 0)
            ? (std::max)(4.0, ratio * (chartH - 6.0))
            : 2.0;
        const double bx = cx - barW * 0.5;
        const double by = baseLineY - barH;

        CairoRoundedRect(cr, bx, by, barW, barH, 4.0);
        if (d.totalDurationSeconds > 0) {
            cairo_set_source_rgb(cr, 0.255, 0.392, 0.871); // #4164DE
        } else {
            cairo_set_source_rgb(cr, 0.800, 0.835, 0.882); // #CBD5E1
        }
        cairo_fill(cr);

        // 柱顶分钟数标签
        int64_t mins = d.totalDurationSeconds / 60;
        std::string valText = (d.totalDurationSeconds > 0 && mins == 0)
            ? "<1m"
            : (mins > 0 ? std::to_string(mins) + "m" : "0");
        GObjPtr<PangoLayout> vLay(pango_cairo_create_layout(cr));
        pango_layout_set_font_description(vLay.get(), valFont.get());
        pango_layout_set_text(vLay.get(), valText.c_str(), -1);
        int vw = 0, vh = 0;
        pango_layout_get_pixel_size(vLay.get(), &vw, &vh);
        cairo_set_source_rgb(cr, d.totalDurationSeconds > 0 ? 0.118 : 0.580,
                             d.totalDurationSeconds > 0 ? 0.161 : 0.639,
                             d.totalDurationSeconds > 0 ? 0.231 : 0.722);
        cairo_move_to(cr, cx - vw * 0.5, (std::max)(2.0, by - vh - 2.0));
        pango_cairo_show_layout(cr, vLay.get());

        // 底部日期标签 (MM-DD)
        std::string dateLbl = d.dateStr.size() >= 10 ? d.dateStr.substr(5, 5) : d.dateStr;
        GObjPtr<PangoLayout> dLay(pango_cairo_create_layout(cr));
        pango_layout_set_font_description(dLay.get(), labelFont.get());
        pango_layout_set_text(dLay.get(), dateLbl.c_str(), -1);
        int dw = 0, dh = 0;
        pango_layout_get_pixel_size(dLay.get(), &dw, &dh);
        cairo_set_source_rgb(cr, 0.392, 0.455, 0.545); // #64748B
        cairo_move_to(cr, cx - dw * 0.5, baseLineY + 4.0);
        pango_cairo_show_layout(cr, dLay.get());
    }

    return FALSE;
}

gboolean ManagementWindowGtk::OnPreviewDraw(GtkWidget* widget, cairo_t* cr, gpointer userData) {
    auto* self = static_cast<ManagementWindowGtk*>(userData);
    GtkAllocation alloc{};
    gtk_widget_get_allocation(widget, &alloc);

    CairoRoundedRect(cr, 0.0, 0.0, alloc.width, alloc.height, 12.0);
    cairo_set_source_rgb(cr, 0.91, 0.93, 0.96); // #E8EEF5
    cairo_fill_preserve(cr);
    cairo_set_source_rgb(cr, 0.89, 0.91, 0.94);
    cairo_set_line_width(cr, 1.0);
    cairo_stroke(cr);

    const int fontSizes[] = {18, 22, 26, 32};
    int fontIdx = self->m_comboFontSize ? gtk_combo_box_get_active(GTK_COMBO_BOX(self->m_comboFontSize)) : 1;
    int fontPt = (fontIdx >= 0 && fontIdx < 4) ? fontSizes[fontIdx] : 22;

    const char* const colors[] = {"#0F172A", "#2563EB", "#39C5BB", "#EA580C", "#7C3AED", "#FFFFFF"};
    int colIdx = self->m_comboTextColor ? gtk_combo_box_get_active(GTK_COMBO_BOX(self->m_comboTextColor)) : 0;
    std::string hexCol = (colIdx >= 0 && colIdx < 6) ? colors[colIdx] : "#0F172A";

    unsigned int r = 15, g = 23, b = 42;
    utils::ParseHexRgb(hexCol, r, g, b);

    bool showRealTime = self->m_comboIdleMode
        ? (gtk_combo_box_get_active(GTK_COMBO_BOX(self->m_comboIdleMode)) == 0)
        : true;

    CapsuleDrawParams params;
    params.opacityPercent = self->m_scaleOpacity
        ? static_cast<int>(gtk_range_get_value(GTK_RANGE(self->m_scaleOpacity)))
        : 85;
    params.textR = r / 255.0;
    params.textG = g / 255.0;
    params.textB = b / 255.0;
    params.statusText = showRealTime ? "CLOCK" : "IDLE";

    if (showRealTime) {
        std::time_t now = std::time(nullptr);
        std::tm localTm{};
        utils::LocalTimeSafe(now, localTm);
        char buf[32] = {0};
        std::snprintf(buf, sizeof(buf), "%02d:%02d:%02d", localTm.tm_hour, localTm.tm_min, localTm.tm_sec);
        params.timeText = buf;
    } else {
        params.timeText = "25:00";
    }

    int capW = 196;
    int capH = 54;
    if (fontPt <= 18) { capW = 176; capH = 48; }
    else if (fontPt <= 22) { capW = 196; capH = 54; }
    else if (fontPt <= 26) { capW = 224; capH = 60; }
    else { capW = 258; capH = 68; }

    PangoFontPtr sf(pango_font_description_new());
    pango_font_description_set_family(sf.get(), "Sans");
    pango_font_description_set_weight(sf.get(), PANGO_WEIGHT_SEMIBOLD);
    pango_font_description_set_absolute_size(sf.get(), (fontPt >= 26 ? 11.5 : 10.5) * PANGO_SCALE);

    PangoFontPtr tf(pango_font_description_new());
    pango_font_description_set_family(tf.get(), "Sans");
    pango_font_description_set_weight(tf.get(), PANGO_WEIGHT_BOLD);
    pango_font_description_set_absolute_size(tf.get(), fontPt * PANGO_SCALE);

    double ox = (alloc.width - capW) * 0.5;
    double oy = (alloc.height - capH) * 0.5;
    cairo_save(cr);
    cairo_translate(cr, ox, oy);
    DrawClockCapsule(cr, capW, capH, params, sf.get(), tf.get());
    cairo_restore(cr);
    return FALSE;
}

void ManagementWindowGtk::OnSaveSettings() {
    std::string rawHkClock = gtk_entry_get_text(GTK_ENTRY(m_entryHotkeyClock));
    std::string rawHkPause = gtk_entry_get_text(GTK_ENTRY(m_entryHotkeyPause));

    utils::HotkeySpec clockSpec{};
    utils::HotkeySpec pauseSpec{};
    if (!utils::ParseHotkeySpec(rawHkClock, clockSpec) ||
        !utils::ParseHotkeySpec(rawHkPause, pauseSpec)) {
        ShowMessageBox(GTK_WINDOW(m_window), GTK_MESSAGE_WARNING, GTK_BUTTONS_OK,
                       "热键格式无效",
                       "请使用类似 Ctrl+Alt+Y、Ctrl+Shift+P 的组合（至少包含一个修饰键和一个字母或数字键）。");
        return;
    }

    std::string fmtClock = utils::FormatHotkeySpec(clockSpec);
    std::string fmtPause = utils::FormatHotkeySpec(pauseSpec);
    if (fmtClock == fmtPause) {
        ShowMessageBox(GTK_WINDOW(m_window), GTK_MESSAGE_WARNING, GTK_BUTTONS_OK,
                       "热键冲突", "两个全局快捷键不能相同。");
        return;
    }

    m_isRefreshingSettings = true;
    gtk_entry_set_text(GTK_ENTRY(m_entryHotkeyClock), fmtClock.c_str());
    gtk_entry_set_text(GTK_ENTRY(m_entryHotkeyPause), fmtPause.c_str());
    m_isRefreshingSettings = false;

    AppConfig config;
    Repository::Instance().LoadConfig(config);

    config.showRealTimeWhenIdle = (gtk_combo_box_get_active(GTK_COMBO_BOX(m_comboIdleMode)) == 0);
    config.clockOpacityPercent = static_cast<int>(gtk_range_get_value(GTK_RANGE(m_scaleOpacity)));

    const int fontSizes[] = {18, 22, 26, 32};
    int fontIdx = gtk_combo_box_get_active(GTK_COMBO_BOX(m_comboFontSize));
    if (fontIdx >= 0 && fontIdx < 4) config.clockFontSize = fontSizes[fontIdx];

    const char* const colors[] = {"#0F172A", "#2563EB", "#39C5BB", "#EA580C", "#7C3AED", "#FFFFFF"};
    int colorIdx = gtk_combo_box_get_active(GTK_COMBO_BOX(m_comboTextColor));
    if (colorIdx >= 0 && colorIdx < 6) config.clockTextColor = colors[colorIdx];

    config.alwaysOnTop = FloatingClockGtk::Instance().IsAlwaysOnTop();
    config.breakMode = (gtk_combo_box_get_active(GTK_COMBO_BOX(m_comboBreakMode)) == 0)
                       ? BreakMode::Auto : BreakMode::Remind;

    const int breakSecs[] = {180, 300, 600, 900, 1200};
    int breakIdx = gtk_combo_box_get_active(GTK_COMBO_BOX(m_comboBreakMinutes));
    if (breakIdx >= 0 && breakIdx < 5) config.breakDurationSeconds = breakSecs[breakIdx];

    config.autoLoopPomodoro = (gtk_switch_get_active(GTK_SWITCH(m_switchAutoLoop)) == TRUE);
    config.multiMonitorBreak = (gtk_switch_get_active(GTK_SWITCH(m_switchMultiMonitor)) == TRUE);
    config.hotkeyToggleClock = fmtClock;
    config.hotkeyTogglePause = fmtPause;
    config.syncFolderPath = utils::Utf8ToWide(m_syncFolderPath);

    config.customMediaPath = utils::Utf8ToWide(m_fullMediaPath);
    config.videoMuted = (gtk_switch_get_active(GTK_SWITCH(m_switchMuted)) == TRUE);

    int curX = 100, curY = 100;
    FloatingClockGtk::Instance().GetPosition(curX, curY);
    config.clockPosX = curX;
    config.clockPosY = curY;

    Repository::Instance().SaveConfig(config);
    FloatingClockGtk::Instance().ApplyConfig(config);
    if (m_onConfigSaved) {
        m_onConfigSaved(config);
    }
    if (m_lblDirty) gtk_label_set_text(GTK_LABEL(m_lblDirty), "✓ 设置已保存");
}

} // namespace linux_ui
} // namespace yanlv
