#pragma once

#include <gtk/gtk.h>

namespace yanlv {
namespace linux_ui {

inline void ApplyModernGtkTheme() {
    static bool applied = false;
    if (applied) return;
    applied = true;

    const char* cssData =
        ".yanlv-root { background-color: #F5F6F8; color: #0F172A; }"
        ".yanlv-card { background-color: #FFFFFF; border: 1px solid #E2E8F0; "
        "              border-radius: 12px; padding: 14px; }"
        ".yanlv-preview-canvas { background-color: #E8EEF5; border: 1px solid #E2E8F0; border-radius: 12px; }"
        ".yanlv-section { font-weight: bold; font-size: 14px; color: #0F172A; }"
        ".yanlv-stat-value { font-weight: bold; font-size: 18px; color: #0F172A; }"
        ".yanlv-muted { font-size: 12px; color: #64748B; }"
        ".yanlv-popup { background-color: #FFFFFF; border: 1px solid #E2E8F0; border-radius: 12px; }"
        "button.suggested-action { background-image: none; background-color: #4164DE; color: #FFFFFF; "
        "                          border: none; border-radius: 8px; font-weight: bold; padding: 6px 14px; }"
        "button.suggested-action:hover { background-color: #3554C4; }"
        "button.destructive-action { background-image: none; background-color: #FFFFFF; color: #DC2626; "
        "                            border: 1px solid #FECACA; border-radius: 6px; padding: 5px 12px; }"
        "button.destructive-action:hover { background-color: #FEF2F2; }";

    GtkCssProvider* provider = gtk_css_provider_new();
    gtk_css_provider_load_from_data(provider, cssData, -1, nullptr);
    GdkScreen* screen = gdk_screen_get_default();
    if (screen) {
        gtk_style_context_add_provider_for_screen(
            screen,
            GTK_STYLE_PROVIDER(provider),
            GTK_STYLE_PROVIDER_PRIORITY_APPLICATION
        );
    }
    g_object_unref(provider);
}

} // namespace linux_ui
} // namespace yanlv
