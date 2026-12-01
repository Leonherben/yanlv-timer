#include "src/linux/quick_start_gtk.h"
#include "src/linux/gtk_utils.h"
#include "src/core/timer_engine.h"
#include "src/db/repository.h"

namespace yanlv {
namespace linux_ui {

QuickStartGtk& QuickStartGtk::Instance() {
    static QuickStartGtk instance;
    return instance;
}

QuickStartGtk::~QuickStartGtk() {
    Destroy();
}

void QuickStartGtk::Destroy() {
    if (m_window) {
        gtk_widget_destroy(m_window);
        m_window = nullptr;
    }
}

void QuickStartGtk::EnsureCreated() {
    if (m_window) return;

    m_window = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    gtk_window_set_title(GTK_WINDOW(m_window), "开始专注");
    gtk_window_set_resizable(GTK_WINDOW(m_window), FALSE);
    gtk_window_set_keep_above(GTK_WINDOW(m_window), TRUE);
    gtk_window_set_skip_taskbar_hint(GTK_WINDOW(m_window), TRUE);
    gtk_container_set_border_width(GTK_CONTAINER(m_window), 14);

    g_signal_connect(m_window, "delete-event", G_CALLBACK(+[](GtkWidget* w, GdkEvent*, gpointer) -> gboolean {
        gtk_widget_hide(w);
        return TRUE;
    }), nullptr);

    g_signal_connect(m_window, "key-press-event", G_CALLBACK(+[](GtkWidget*, GdkEventKey* ev, gpointer d) -> gboolean {
        auto* self = static_cast<QuickStartGtk*>(d);
        if (ev->keyval == GDK_KEY_Escape) {
            self->Hide();
            return TRUE;
        }
        if (ev->keyval == GDK_KEY_Return || ev->keyval == GDK_KEY_KP_Enter) {
            self->OnStartClicked();
            return TRUE;
        }
        return FALSE;
    }), this);

    auto onFocusOut = +[](GtkWidget*, GdkEventFocus*, gpointer d) -> gboolean {
        auto* self = static_cast<QuickStartGtk*>(d);
        if (self->m_inModalDialog) return FALSE;
        gboolean popupShown = FALSE;
        if (self->m_comboCategory) {
            g_object_get(self->m_comboCategory, "popup-shown", &popupShown, nullptr);
        }
        if (!popupShown) {
            self->Hide();
        }
        return FALSE;
    };
    g_signal_connect(m_window, "focus-out-event", G_CALLBACK(onFocusOut), this);

    GtkWidget* vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
    gtk_container_add(GTK_CONTAINER(m_window), vbox);

    // 类别行
    GtkWidget* rowCat = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    gtk_box_pack_start(GTK_BOX(vbox), rowCat, FALSE, FALSE, 0);
    GtkWidget* lblCat = gtk_label_new("专注类别");
    gtk_widget_set_size_request(lblCat, 72, -1);
    gtk_label_set_xalign(GTK_LABEL(lblCat), 0.0f);
    m_comboCategory = gtk_combo_box_text_new();
    gtk_widget_set_size_request(m_comboCategory, 160, -1);
    GtkWidget* btnAdd = gtk_button_new_with_label("+");
    g_signal_connect(btnAdd, "clicked", G_CALLBACK(+[](GtkButton*, gpointer d) {
        static_cast<QuickStartGtk*>(d)->OnAddCategoryClicked();
    }), this);
    gtk_box_pack_start(GTK_BOX(rowCat), lblCat, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(rowCat), m_comboCategory, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(rowCat), btnAdd, FALSE, FALSE, 0);

    // 预设时长按钮
    GtkWidget* rowPreset = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    gtk_box_pack_start(GTK_BOX(vbox), rowPreset, FALSE, FALSE, 0);
    GtkWidget* lblPreset = gtk_label_new("预设时长");
    gtk_widget_set_size_request(lblPreset, 72, -1);
    gtk_label_set_xalign(GTK_LABEL(lblPreset), 0.0f);
    gtk_box_pack_start(GTK_BOX(rowPreset), lblPreset, FALSE, FALSE, 0);

    auto addPreset = [&](const char* text, int minutes) {
        GtkWidget* btn = gtk_button_new_with_label(text);
        g_object_set_data(G_OBJECT(btn), "minutes", GINT_TO_POINTER(minutes));
        g_signal_connect(btn, "clicked", G_CALLBACK(+[](GtkButton* b, gpointer d) {
            auto* self = static_cast<QuickStartGtk*>(d);
            int mins = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(b), "minutes"));
            gtk_spin_button_set_value(GTK_SPIN_BUTTON(self->m_spinMinutes), mins);
        }), this);
        gtk_box_pack_start(GTK_BOX(rowPreset), btn, TRUE, TRUE, 0);
    };
    addPreset("25m", 25);
    addPreset("45m", 45);
    addPreset("60m", 60);

    // 自定义分钟数
    GtkWidget* rowCustom = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    gtk_box_pack_start(GTK_BOX(vbox), rowCustom, FALSE, FALSE, 0);
    GtkWidget* lblCustom = gtk_label_new("自定义(分)");
    gtk_widget_set_size_request(lblCustom, 72, -1);
    gtk_label_set_xalign(GTK_LABEL(lblCustom), 0.0f);
    m_spinMinutes = gtk_spin_button_new_with_range(1, 360, 5);
    gtk_spin_button_set_value(GTK_SPIN_BUTTON(m_spinMinutes), 25);
    gtk_box_pack_start(GTK_BOX(rowCustom), lblCustom, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(rowCustom), m_spinMinutes, FALSE, FALSE, 0);

    // 开始按钮
    GtkWidget* btnStart = gtk_button_new_with_label("开始专注");
    gtk_style_context_add_class(gtk_widget_get_style_context(btnStart), "suggested-action");
    g_signal_connect(btnStart, "clicked", G_CALLBACK(+[](GtkButton*, gpointer d) {
        static_cast<QuickStartGtk*>(d)->OnStartClicked();
    }), this);
    gtk_box_pack_start(GTK_BOX(vbox), btnStart, FALSE, FALSE, 4);
}

void QuickStartGtk::PopulateCategories() {
    gtk_combo_box_text_remove_all(GTK_COMBO_BOX_TEXT(m_comboCategory));
    m_categories = Repository::Instance().GetAllCategories();

    AppConfig config;
    Repository::Instance().LoadConfig(config);

    int selIdx = 0;
    for (size_t i = 0; i < m_categories.size(); ++i) {
        gtk_combo_box_text_append_text(
            GTK_COMBO_BOX_TEXT(m_comboCategory),
            utils::WideToUtf8(m_categories[i].name).c_str()
        );
        if (m_categories[i].id == config.lastCategoryId) {
            selIdx = static_cast<int>(i);
        }
    }
    gtk_combo_box_set_active(GTK_COMBO_BOX(m_comboCategory), selIdx);

    int lastMin = static_cast<int>(config.lastDurationSeconds / 60);
    if (lastMin <= 0) lastMin = 25;
    gtk_spin_button_set_value(GTK_SPIN_BUTTON(m_spinMinutes), lastMin);
}

void QuickStartGtk::ShowNear(int anchorX, int anchorY) {
    EnsureCreated();
    PopulateCategories();
    gtk_window_move(GTK_WINDOW(m_window), anchorX, anchorY + 60);
    gtk_widget_show_all(m_window);
    gtk_window_present(GTK_WINDOW(m_window));
}

void QuickStartGtk::Hide() {
    if (m_window) {
        gtk_widget_hide(m_window);
    }
}

void QuickStartGtk::OnAddCategoryClicked() {
    m_inModalDialog = true;
    GtkWidget* dlg = gtk_dialog_new_with_buttons(
        "新建学习类别",
        GTK_WINDOW(m_window),
        GTK_DIALOG_MODAL,
        "取消", GTK_RESPONSE_CANCEL,
        "确定", GTK_RESPONSE_ACCEPT,
        nullptr
    );
    GtkWidget* content = gtk_dialog_get_content_area(GTK_DIALOG(dlg));
    gtk_container_set_border_width(GTK_CONTAINER(content), 12);
    GtkWidget* entry = gtk_entry_new();
    gtk_entry_set_placeholder_text(GTK_ENTRY(entry), "请输入新的学习类别名称");
    gtk_entry_set_activates_default(GTK_ENTRY(entry), TRUE);
    gtk_dialog_set_default_response(GTK_DIALOG(dlg), GTK_RESPONSE_ACCEPT);
    gtk_box_pack_start(GTK_BOX(content), entry, FALSE, FALSE, 4);
    gtk_widget_show_all(dlg);

    if (gtk_dialog_run(GTK_DIALOG(dlg)) == GTK_RESPONSE_ACCEPT) {
        std::string raw = gtk_entry_get_text(GTK_ENTRY(entry));
        size_t first = raw.find_first_not_of(" \t\r\n");
        if (first != std::string::npos) {
            size_t last = raw.find_last_not_of(" \t\r\n");
            std::wstring name = utils::Utf8ToWide(raw.substr(first, last - first + 1));
            int64_t newId = Repository::Instance().AddCategory(name);
            if (newId > 0) {
                AppConfig cfg;
                Repository::Instance().LoadConfig(cfg);
                cfg.lastCategoryId = newId;
                Repository::Instance().SaveConfig(cfg);
            } else {
                ShowMessageBox(GTK_WINDOW(m_window), GTK_MESSAGE_WARNING, GTK_BUTTONS_OK,
                               "添加失败", "可能已存在同名类别。");
            }
        }
    }
    gtk_widget_destroy(dlg);
    m_inModalDialog = false;
    PopulateCategories();
    gtk_window_present(GTK_WINDOW(m_window));
}

void QuickStartGtk::OnStartClicked() {
    int idx = gtk_combo_box_get_active(GTK_COMBO_BOX(m_comboCategory));
    int64_t catId = 1;
    if (idx >= 0 && idx < static_cast<int>(m_categories.size())) {
        catId = m_categories[idx].id;
    }

    int minutes = gtk_spin_button_get_value_as_int(GTK_SPIN_BUTTON(m_spinMinutes));
    if (minutes <= 0) minutes = 1;
    if (minutes > 360) minutes = 360;
    int64_t durationSeconds = static_cast<int64_t>(minutes) * 60;

    AppConfig cfg;
    Repository::Instance().LoadConfig(cfg);
    cfg.lastCategoryId = catId;
    cfg.lastDurationSeconds = durationSeconds;
    Repository::Instance().SaveConfig(cfg);

    Hide();
    TimerEngine::Instance().StartStudy(catId, durationSeconds);
}

} // namespace linux_ui
} // namespace yanlv
