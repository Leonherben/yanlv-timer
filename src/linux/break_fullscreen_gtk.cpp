#include "src/linux/break_fullscreen_gtk.h"
#include "src/linux/floating_clock_gtk.h"
#include "src/linux/gtk_utils.h"
#include "src/core/timer_engine.h"
#include "src/db/repository.h"
#include <gdk/gdkx.h>
#include <algorithm>
#include <cctype>
#include <cstdio>

namespace yanlv {
namespace linux_ui {

namespace {
bool IsVideoFileUtf8(const std::string& path) {
    size_t dot = path.find_last_of('.');
    if (dot == std::string::npos) return false;
    std::string ext = path.substr(dot);
    for (char& c : ext) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return (ext == ".mp4" || ext == ".wmv" || ext == ".avi" ||
            ext == ".mkv" || ext == ".mov" || ext == ".m4v" ||
            ext == ".webm" || ext == ".flv" || ext == ".mpg" || ext == ".mpeg");
}
} // namespace

BreakFullscreenGtk& BreakFullscreenGtk::Instance() {
    static BreakFullscreenGtk instance;
    return instance;
}

BreakFullscreenGtk::~BreakFullscreenGtk() {
    CloseSecondaryBlackouts();
    ReleaseMediaResources();
    if (m_window) {
        gtk_widget_destroy(m_window);
        m_window = nullptr;
    }
}

void BreakFullscreenGtk::EnsureWindow() {
    if (m_window) return;

    m_window = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    gtk_window_set_title(GTK_WINDOW(m_window), "言律时钟 - 5分钟全屏休息");
    gtk_window_set_decorated(GTK_WINDOW(m_window), FALSE);
    gtk_window_set_keep_above(GTK_WINDOW(m_window), TRUE);

    GtkCssProvider* css = gtk_css_provider_new();
    gtk_css_provider_load_from_data(css,
        ".break-root { background-color: #0a0a0f; }"
        ".break-pill { background-color: rgba(15, 20, 30, 0.78); color: #f2f2f8; "
        "              border-radius: 17px; padding: 6px 16px; font-weight: bold; font-size: 16px; }"
        ".break-skip { background-color: rgba(20, 22, 32, 0.72); color: #f2f2f8; "
        "              border: 1px solid rgba(255,255,255,0.22); border-radius: 14px; "
        "              padding: 6px 20px; font-size: 13px; }",
        -1, nullptr);
    gtk_style_context_add_provider_for_screen(
        gdk_screen_get_default(), GTK_STYLE_PROVIDER(css), GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
    g_object_unref(css);

    gtk_style_context_add_class(gtk_widget_get_style_context(m_window), "break-root");

    g_signal_connect(m_window, "delete-event", G_CALLBACK(+[](GtkWidget*, GdkEvent*, gpointer d) -> gboolean {
        static_cast<BreakFullscreenGtk*>(d)->CloseBreak();
        FloatingClockGtk::Instance().Show();
        return TRUE;
    }), this);

    g_signal_connect(m_window, "key-press-event", G_CALLBACK(+[](GtkWidget*, GdkEventKey* ev, gpointer d) -> gboolean {
        if (ev->keyval == GDK_KEY_Escape) {
            static_cast<BreakFullscreenGtk*>(d)->CloseBreak();
            FloatingClockGtk::Instance().Show();
            return TRUE;
        }
        return FALSE;
    }), this);

    GtkWidget* overlay = gtk_overlay_new();
    gtk_container_add(GTK_CONTAINER(m_window), overlay);

    m_canvas = gtk_drawing_area_new();
    g_signal_connect(m_canvas, "draw", G_CALLBACK(OnCanvasDraw), this);
    gtk_container_add(GTK_CONTAINER(overlay), m_canvas);

    m_lblCountdown = gtk_label_new("05:00");
    gtk_style_context_add_class(gtk_widget_get_style_context(m_lblCountdown), "break-pill");
    gtk_widget_set_halign(m_lblCountdown, GTK_ALIGN_END);
    gtk_widget_set_valign(m_lblCountdown, GTK_ALIGN_START);
    gtk_widget_set_margin_top(m_lblCountdown, 24);
    gtk_widget_set_margin_end(m_lblCountdown, 28);
    gtk_overlay_add_overlay(GTK_OVERLAY(overlay), m_lblCountdown);

    GtkWidget* btnSkip = gtk_button_new_with_label("结束休息");
    gtk_style_context_add_class(gtk_widget_get_style_context(btnSkip), "break-skip");
    gtk_widget_set_halign(btnSkip, GTK_ALIGN_CENTER);
    gtk_widget_set_valign(btnSkip, GTK_ALIGN_END);
    gtk_widget_set_margin_bottom(btnSkip, 28);
    g_signal_connect(btnSkip, "clicked", G_CALLBACK(+[](GtkButton*, gpointer d) {
        TimerEngine::Instance().SkipBreak();
        static_cast<BreakFullscreenGtk*>(d)->CloseBreak();
        FloatingClockGtk::Instance().Show();
    }), this);
    gtk_overlay_add_overlay(GTK_OVERLAY(overlay), btnSkip);
}

bool BreakFullscreenGtk::StartMpvVideo(const std::string& path, bool muted) {
    GdkWindow* gdkWin = gtk_widget_get_window(m_canvas);
    if (!gdkWin || !GDK_IS_X11_WINDOW(gdkWin)) {
        return false;
    }

    MpvPtr mpv(mpv_create());
    if (!mpv) return false;

    int64_t wid = static_cast<int64_t>(GDK_WINDOW_XID(gdkWin));
    mpv_set_option(mpv.get(), "wid", MPV_FORMAT_INT64, &wid);
    mpv_set_option_string(mpv.get(), "loop-file", "inf");
    mpv_set_option_string(mpv.get(), "mute", muted ? "yes" : "no");
    mpv_set_option_string(mpv.get(), "keepaspect", "yes");
    mpv_set_option_string(mpv.get(), "hwdec", "auto-safe");
    mpv_set_option_string(mpv.get(), "input-default-bindings", "no");
    mpv_set_option_string(mpv.get(), "input-vo-keyboard", "no");

    if (mpv_initialize(mpv.get()) < 0) {
        return false;
    }

    const char* cmd[] = {"loadfile", path.c_str(), nullptr};
    if (mpv_command_async(mpv.get(), 0, cmd) < 0) {
        return false;
    }
    m_mpv = std::move(mpv);
    m_isVideoPlaying = true;
    return true;
}

bool BreakFullscreenGtk::ShowBreak(const std::string& mediaPath, bool videoMuted) {
    EnsureWindow();
    ReleaseMediaResources();

    gtk_widget_show_all(m_window);

    // 多显示器支持：在悬浮时钟当前所在的显示器上全屏
    GtkWindow* clockWin = FloatingClockGtk::Instance().GetGtkWindow();
    GdkWindow* clockGdk = clockWin ? gtk_widget_get_window(GTK_WIDGET(clockWin)) : nullptr;
    GdkDisplay* display = gtk_widget_get_display(m_window);
    GdkScreen* screen = gtk_widget_get_screen(m_window);
    int targetMonitor = -1;
    if (clockGdk && display) {
        GdkMonitor* mon = gdk_display_get_monitor_at_window(display, clockGdk);
        int nMon = gdk_display_get_n_monitors(display);
        for (int i = 0; i < nMon; ++i) {
            if (gdk_display_get_monitor(display, i) == mon) {
                targetMonitor = i;
                break;
            }
        }
    }
    if (targetMonitor >= 0 && screen) {
        gtk_window_fullscreen_on_monitor(GTK_WINDOW(m_window), screen, targetMonitor);
    } else {
        gtk_window_fullscreen(GTK_WINDOW(m_window));
    }

    AppConfig cfg;
    Repository::Instance().LoadConfig(cfg);
    CloseSecondaryBlackouts();
    if (cfg.multiMonitorBreak && display && screen) {
        ShowSecondaryBlackouts(display, screen, targetMonitor >= 0 ? targetMonitor : 0);
    }

    gtk_window_present(GTK_WINDOW(m_window));

    if (!mediaPath.empty() && IsVideoFileUtf8(mediaPath)) {
        if (StartMpvVideo(mediaPath, videoMuted)) {
            return true;
        }
    }

    if (!mediaPath.empty() && !IsVideoFileUtf8(mediaPath)) {
        GError* err = nullptr;
        m_pixbuf.reset(gdk_pixbuf_new_from_file(mediaPath.c_str(), &err));
        if (err) g_error_free(err);
    }
    if (!m_pixbuf) {
        std::string fallback = ResolveAssetPathUtf8("assets/default_relax.jpg");
        if (!fallback.empty()) {
            GError* err = nullptr;
            m_pixbuf.reset(gdk_pixbuf_new_from_file(fallback.c_str(), &err));
            if (err) g_error_free(err);
        }
    }

    gtk_widget_queue_draw(m_canvas);
    return true;
}

void BreakFullscreenGtk::ReleaseMediaResources() {
    m_mpv.reset();
    m_isVideoPlaying = false;
    m_pixbuf.reset();
}

void BreakFullscreenGtk::ShowSecondaryBlackouts(GdkDisplay* display, GdkScreen* screen, int primaryMonitor) {
    CloseSecondaryBlackouts();
    int nMon = gdk_display_get_n_monitors(display);
    if (nMon <= 1) return;

    auto onBlackoutDraw = +[](GtkWidget* widget, cairo_t* cr, gpointer) -> gboolean {
        (void)widget;
        cairo_set_source_rgb(cr, 0.04, 0.04, 0.06);
        cairo_paint(cr);
        return TRUE;
    };
    auto onBlackoutKey = +[](GtkWidget*, GdkEventKey* event, gpointer) -> gboolean {
        if (event && event->keyval == GDK_KEY_Escape) {
            BreakFullscreenGtk::Instance().CloseBreak();
            FloatingClockGtk::Instance().Show();
            return TRUE;
        }
        return FALSE;
    };

    for (int i = 0; i < nMon; ++i) {
        if (i == primaryMonitor) continue;
        GtkWidget* bw = gtk_window_new(GTK_WINDOW_TOPLEVEL);
        gtk_window_set_decorated(GTK_WINDOW(bw), FALSE);
        gtk_window_set_keep_above(GTK_WINDOW(bw), TRUE);
        gtk_window_set_skip_taskbar_hint(GTK_WINDOW(bw), TRUE);
        gtk_widget_set_app_paintable(bw, TRUE);
        g_signal_connect(bw, "draw", G_CALLBACK(onBlackoutDraw), nullptr);
        g_signal_connect(bw, "key-press-event", G_CALLBACK(onBlackoutKey), nullptr);
        gtk_widget_show_all(bw);
        gtk_window_fullscreen_on_monitor(GTK_WINDOW(bw), screen, i);
        m_blackoutWindows.push_back(bw);
    }
}

void BreakFullscreenGtk::CloseSecondaryBlackouts() {
    for (GtkWidget* bw : m_blackoutWindows) {
        if (bw) gtk_widget_destroy(bw);
    }
    m_blackoutWindows.clear();
}

void BreakFullscreenGtk::CloseBreak() {
    CloseSecondaryBlackouts();
    if (m_window && gtk_widget_get_visible(m_window)) {
        gtk_window_unfullscreen(GTK_WINDOW(m_window));
        gtk_widget_hide(m_window);
    }
    ReleaseMediaResources();
}

bool BreakFullscreenGtk::IsActive() const {
    return m_window && gtk_widget_get_visible(m_window);
}

void BreakFullscreenGtk::UpdateCountdown(int64_t remainingSeconds) {
    int64_t clamped = remainingSeconds > 0 ? remainingSeconds : 0;
    int64_t mins = clamped / 60;
    int64_t secs = clamped % 60;
    char buf[32] = {0};
    std::snprintf(buf, sizeof(buf), "%02lld:%02lld",
                  static_cast<long long>(mins), static_cast<long long>(secs));
    m_countdownText = buf;
    if (m_lblCountdown) {
        gtk_label_set_text(GTK_LABEL(m_lblCountdown), m_countdownText.c_str());
    }
}

gboolean BreakFullscreenGtk::OnCanvasDraw(GtkWidget* widget, cairo_t* cr, gpointer userData) {
    auto* self = static_cast<BreakFullscreenGtk*>(userData);
    if (self->m_isVideoPlaying) {
        return FALSE;
    }

    GtkAllocation alloc{};
    gtk_widget_get_allocation(widget, &alloc);
    double w = alloc.width;
    double h = alloc.height;

    cairo_set_source_rgb(cr, 0.04, 0.04, 0.06);
    cairo_paint(cr);

    if (self->m_pixbuf) {
        double iw = gdk_pixbuf_get_width(self->m_pixbuf.get());
        double ih = gdk_pixbuf_get_height(self->m_pixbuf.get());
        if (iw > 0 && ih > 0) {
            double scale = (std::min)(w / iw, h / ih);
            double dw = iw * scale;
            double dh = ih * scale;
            double dx = (w - dw) * 0.5;
            double dy = (h - dh) * 0.5;

            cairo_save(cr);
            cairo_translate(cr, dx, dy);
            cairo_scale(cr, scale, scale);
            gdk_cairo_set_source_pixbuf(cr, self->m_pixbuf.get(), 0.0, 0.0);
            cairo_paint(cr);
            cairo_restore(cr);
        }
    } else {
        cairo_set_source_rgb(cr, 0.06, 0.08, 0.12);
        cairo_paint(cr);
        cairo_set_source_rgba(cr, 0.18, 0.42, 0.55, 0.18);
        cairo_arc(cr, w * 0.5, h * 0.45, 280.0, 0.0, 2.0 * 3.14159265358979323846);
        cairo_fill(cr);
    }
    return TRUE;
}

} // namespace linux_ui
} // namespace yanlv
