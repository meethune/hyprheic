#include "wallpaper-config.hpp"
#include "wallpaper-select.hpp"

#include <cstdlib>
#include <gtk/gtk.h>
#include <iostream>
#include <stdexcept>

static bool displayAvailable() {
    static const bool available = gtk_init_check();
    return available;
}

static int showResult(const Hyprheic::SSelectionResult& result) {
    if (!displayAvailable()) {
        std::cerr << "hyprheic-select: Could not open a display.\n" << result.text << '\n';
        return 1;
    }

    auto* window = GTK_WINDOW(gtk_window_new());
    gtk_window_set_title(window, "HEIC wallpaper selection");
    gtk_window_set_default_size(window, 600, 420);

    auto* scroll = GTK_SCROLLED_WINDOW(gtk_scrolled_window_new());
    auto* view   = GTK_TEXT_VIEW(gtk_text_view_new());
    gtk_text_view_set_editable(view, FALSE);
    gtk_text_view_set_monospace(view, TRUE);
    gtk_text_view_set_wrap_mode(view, GTK_WRAP_WORD_CHAR);
    gtk_text_view_set_top_margin(view, 12);
    gtk_text_view_set_bottom_margin(view, 12);
    gtk_text_view_set_left_margin(view, 12);
    gtk_text_view_set_right_margin(view, 12);
    g_autofree char* text = g_utf8_make_valid(result.text.data(), result.text.size());
    gtk_text_buffer_set_text(gtk_text_view_get_buffer(view), text, -1);
    gtk_scrolled_window_set_child(scroll, GTK_WIDGET(view));
    gtk_window_set_child(window, GTK_WIDGET(scroll));

    g_autoptr(GMainLoop) loop = g_main_loop_new(nullptr, FALSE);
    g_signal_connect(window, "close-request", G_CALLBACK(+[](GtkWindow*, gpointer data) -> gboolean {
                         g_main_loop_quit(static_cast<GMainLoop*>(data));
                         return FALSE;
                     }),
                     loop);
    gtk_window_present(window);
    g_main_loop_run(loop);
    return result.saved ? 0 : 1;
}

int main() {
    // Copy the launch environment before any desktop integration is initialized.
    const auto*       signature = std::getenv("HYPRLAND_INSTANCE_SIGNATURE");
    const std::string instance  = signature ? signature : "";
    try {
        const auto path = Hyprheic::chooseHeic();
        const auto save = [](std::string_view output, std::string_view wallpaper) {
            // Initialize GTK after the focus snapshot, but before changing the selection.
            if (!displayAvailable())
                throw std::runtime_error("The result window cannot be displayed.");
            Hyprheic::saveSelection(output, wallpaper);
        };
        const auto result = Hyprheic::inspectSelection(path, instance, Hyprheic::runCommand, save);
        return result ? showResult(*result) : 0;
    } catch (const std::exception& error) { return showResult({false, error.what()}); }
}
