#pragma once

#include "src/core/timer_types.h"
#include <gtk/gtk.h>
#include <vector>

namespace yanlv {
namespace linux_ui {

class QuickStartGtk {
public:
    static QuickStartGtk& Instance();

    void ShowNear(int anchorX, int anchorY);
    void Hide();
    void Destroy();

private:
    QuickStartGtk() = default;
    ~QuickStartGtk();
    QuickStartGtk(const QuickStartGtk&) = delete;
    QuickStartGtk& operator=(const QuickStartGtk&) = delete;

    void EnsureCreated();
    void PopulateCategories();
    void OnAddCategoryClicked();
    void OnStartClicked();

    GtkWidget* m_window = nullptr;
    GtkWidget* m_comboCategory = nullptr;
    GtkWidget* m_spinMinutes = nullptr;
    bool m_inModalDialog = false;
    std::vector<Category> m_categories;
};

} // namespace linux_ui
} // namespace yanlv
