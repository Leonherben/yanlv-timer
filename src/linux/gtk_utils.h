#pragma once

#include "src/utils/platform_utils.h"
#include "src/utils/raii.h"
#include <gtk/gtk.h>
#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <sstream>
#include <string>

namespace yanlv {
namespace linux_ui {

inline std::string FormatDurationUtf8(int64_t seconds) {
    int64_t hrs = seconds / 3600;
    int64_t mins = (seconds % 3600) / 60;
    int64_t secs = seconds % 60;

    std::ostringstream ss;
    if (hrs > 0) {
        ss << hrs << "小时 " << mins << "分 " << secs << "秒";
    } else if (mins > 0) {
        ss << mins << "分 " << secs << "秒";
    } else {
        ss << secs << "秒";
    }
    return ss.str();
}

inline std::string FormatTimestampUtf8(int64_t timestamp) {
    std::time_t t = static_cast<std::time_t>(timestamp);
    std::tm tmVal{};
    utils::LocalTimeSafe(t, tmVal);
    char buf[32] = {0};
    std::strftime(buf, sizeof(buf), "%Y-%m-%d %H:%M", &tmVal);
    return std::string(buf);
}

inline std::string ResolveAssetPathUtf8(const std::string& relAsset) {
    namespace fs = std::filesystem;
    std::string nextToExe = utils::WideToUtf8(utils::ResolveExeRelativePath(utils::Utf8ToWide(relAsset)));
    if (fs::exists(nextToExe)) {
        return nextToExe;
    }
    // Fallback when installed under ~/.local/share/yanlv-timer or /usr/share/yanlv-timer
    const char* home = std::getenv("HOME");
    if (home && home[0] != '\0') {
        std::string userShare = std::string(home) + "/.local/share/yanlv-timer/" + relAsset;
        if (fs::exists(userShare)) {
            return userShare;
        }
    }
    std::string sysShare = std::string("/usr/share/yanlv-timer/") + relAsset;
    if (fs::exists(sysShare)) {
        return sysShare;
    }
    // Fallback when running directly from build-linux/bin/ inside repo
    std::string exeParent2 = utils::WideToUtf8(utils::GetExecutableDir()) + "/../../" + relAsset;
    if (fs::exists(exeParent2)) {
        return fs::weakly_canonical(exeParent2).string();
    }
    if (fs::exists(relAsset)) {
        return fs::weakly_canonical(relAsset).string();
    }
    return {};
}

inline std::string GetLinuxDataDirUtf8() {
    const char* xdgData = std::getenv("XDG_DATA_HOME");
    std::string base;
    if (xdgData && xdgData[0] != '\0') {
        base = xdgData;
    } else {
        const char* home = std::getenv("HOME");
        base = (home && home[0] != '\0') ? (std::string(home) + "/.local/share") : ".";
    }
    return base + "/YanlvTimer";
}

inline void OpenWithSystemHandler(const std::string& target) {
    if (target.empty()) return;
    std::string uri = target;
    if (target.rfind("http://", 0) != 0 && target.rfind("https://", 0) != 0 && target.rfind("file://", 0) != 0) {
        GError* err = nullptr;
        gchar* converted = g_filename_to_uri(target.c_str(), nullptr, &err);
        if (converted) {
            uri = converted;
            g_free(converted);
        }
        if (err) g_error_free(err);
    }
    GError* launchErr = nullptr;
    gtk_show_uri_on_window(nullptr, uri.c_str(), GDK_CURRENT_TIME, &launchErr);
    if (launchErr) {
        g_error_free(launchErr);
    }
}

inline void ShowMessageBox(GtkWindow* parent, GtkMessageType type, GtkButtonsType buttons,
                           const std::string& title, const std::string& body) {
    GtkWidget* dlg = gtk_message_dialog_new(
        parent,
        GTK_DIALOG_MODAL,
        type,
        buttons,
        "%s",
        title.c_str()
    );
    gtk_message_dialog_format_secondary_text(GTK_MESSAGE_DIALOG(dlg), "%s", body.c_str());
    gtk_window_set_keep_above(GTK_WINDOW(dlg), TRUE);
    gtk_dialog_run(GTK_DIALOG(dlg));
    gtk_widget_destroy(dlg);
}

inline void CairoRoundedRect(cairo_t* cr, double x, double y, double w, double h, double r) {
    const double deg = 3.14159265358979323846 / 180.0;
    double radius = r;
    if (radius > w * 0.5) radius = w * 0.5;
    if (radius > h * 0.5) radius = h * 0.5;

    cairo_new_sub_path(cr);
    cairo_arc(cr, x + w - radius, y + radius, radius, -90 * deg, 0 * deg);
    cairo_arc(cr, x + w - radius, y + h - radius, radius, 0 * deg, 90 * deg);
    cairo_arc(cr, x + radius, y + h - radius, radius, 90 * deg, 180 * deg);
    cairo_arc(cr, x + radius, y + radius, radius, 180 * deg, 270 * deg);
    cairo_close_path(cr);
}

struct PangoFontDeleter {
    void operator()(PangoFontDescription* desc) const noexcept {
        if (desc) pango_font_description_free(desc);
    }
};
using PangoFontPtr = utils::UniqueHandle<PangoFontDescription*, PangoFontDeleter>;

template <typename T>
struct GObjectDeleter {
    void operator()(T* obj) const noexcept {
        if (obj) g_object_unref(obj);
    }
};

template <typename T>
using GObjPtr = utils::UniqueHandle<T*, GObjectDeleter<T>>;

struct CapsuleDrawParams {
    int opacityPercent = 85;
    double textR = 0.06, textG = 0.09, textB = 0.16;
    double accentR = 0.14, accentG = 0.39, accentB = 0.92;
    std::string statusText = "IDLE";
    std::string timeText = "25:00";
};

inline void DrawClockCapsule(cairo_t* cr, int width, int height,
                             const CapsuleDrawParams& params,
                             PangoFontDescription* statusFont,
                             PangoFontDescription* timeFont) {
    double bgAlpha = static_cast<double>(std::clamp(params.opacityPercent, 0, 100)) / 100.0;
    double r = static_cast<double>(height) / 2.0 - 2.0;

    if (params.opacityPercent > 0) {
        CairoRoundedRect(cr, 2.0, 2.0, width - 4.0, height - 4.0, r);
        cairo_set_source_rgba(cr, 0.99, 0.99, 1.0, bgAlpha);
        cairo_fill_preserve(cr);
        cairo_set_source_rgba(cr, 0.80, 0.83, 0.88, (std::min)(0.88, bgAlpha * 0.85));
        cairo_set_line_width(cr, 1.2);
        cairo_stroke(cr);
    }

    // 状态呼吸圆点
    double dotX = 16.0;
    double dotY = height * 0.5;
    cairo_arc(cr, dotX, dotY, 4.2, 0.0, 2.0 * 3.14159265358979323846);
    cairo_set_source_rgba(cr, params.accentR, params.accentG, params.accentB, 1.0);
    cairo_fill(cr);

    // 状态文字
    GObjPtr<PangoLayout> statusLayout(pango_cairo_create_layout(cr));
    pango_layout_set_font_description(statusLayout.get(), statusFont);
    pango_layout_set_text(statusLayout.get(), params.statusText.c_str(), -1);

    int sw = 0, sh = 0;
    pango_layout_get_pixel_size(statusLayout.get(), &sw, &sh);
    double statusAreaLeft = dotX + 7.0;
    double statusAreaWidth = 46.0;
    cairo_set_source_rgba(cr, params.accentR, params.accentG, params.accentB, 1.0);
    cairo_move_to(cr, statusAreaLeft + (statusAreaWidth - sw) * 0.5, (height - sh) * 0.5);
    pango_cairo_show_layout(cr, statusLayout.get());

    // 垂直分割线
    double sepX = statusAreaLeft + statusAreaWidth + 6.0;
    cairo_set_source_rgba(cr, 0.85, 0.88, 0.92, (std::min)(0.80, bgAlpha * 0.80));
    cairo_set_line_width(cr, 1.0);
    cairo_move_to(cr, sepX, 14.0);
    cairo_line_to(cr, sepX, height - 14.0);
    cairo_stroke(cr);

    // 时间数字
    GObjPtr<PangoLayout> timeLayout(pango_cairo_create_layout(cr));
    pango_layout_set_font_description(timeLayout.get(), timeFont);
    pango_layout_set_text(timeLayout.get(), params.timeText.c_str(), -1);

    int tw = 0, th = 0;
    pango_layout_get_pixel_size(timeLayout.get(), &tw, &th);
    double timeAreaLeft = sepX + 4.0;
    double timeAreaWidth = (width - 8.0) - timeAreaLeft;
    cairo_set_source_rgba(cr, params.textR, params.textG, params.textB, 1.0);
    cairo_move_to(cr, timeAreaLeft + (timeAreaWidth - tw) * 0.5, (height - th) * 0.5);
    pango_cairo_show_layout(cr, timeLayout.get());
}

} // namespace linux_ui
} // namespace yanlv
