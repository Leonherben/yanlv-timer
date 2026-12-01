#pragma once

#include "src/linux/gtk_utils.h"
#include <gtk/gtk.h>
#include <mpv/client.h>
#include <cstdint>
#include <string>
#include <vector>

namespace yanlv {
namespace linux_ui {

struct MpvDeleter {
    void operator()(mpv_handle* ctx) const noexcept {
        if (ctx) mpv_terminate_destroy(ctx);
    }
};
using MpvPtr = utils::UniqueHandle<mpv_handle*, MpvDeleter>;

class BreakFullscreenGtk {
public:
    static BreakFullscreenGtk& Instance();

    bool ShowBreak(const std::string& mediaPath = "", bool videoMuted = true);
    void CloseBreak();
    bool IsActive() const;
    void UpdateCountdown(int64_t remainingSeconds);

private:
    BreakFullscreenGtk() = default;
    ~BreakFullscreenGtk();
    BreakFullscreenGtk(const BreakFullscreenGtk&) = delete;
    BreakFullscreenGtk& operator=(const BreakFullscreenGtk&) = delete;

    void EnsureWindow();
    void ShowSecondaryBlackouts(GdkDisplay* display, GdkScreen* screen, int primaryMonitor);
    void CloseSecondaryBlackouts();
    void ReleaseMediaResources();
    bool StartMpvVideo(const std::string& path, bool muted);
    static gboolean OnCanvasDraw(GtkWidget* widget, cairo_t* cr, gpointer userData);

    GtkWidget* m_window = nullptr;
    std::vector<GtkWidget*> m_blackoutWindows;
    GtkWidget* m_canvas = nullptr;
    GtkWidget* m_lblCountdown = nullptr;
    GObjPtr<GdkPixbuf> m_pixbuf;
    MpvPtr m_mpv;
    bool m_isVideoPlaying = false;
    std::string m_countdownText = "05:00";
};

} // namespace linux_ui
} // namespace yanlv
