#pragma once

#include <gtk/gtk.h>
#include <string>

namespace swiftnote {

// Opens the native GTK4 Print Dialog (GtkPrintOperation) and prints `pdf_path_utf8`
// via Poppler-GLib pure vector Cairo rendering (`poppler_page_render_for_printing`).
[[nodiscard]] bool print_linux_pdf_file(
    GtkWindow* parent,
    const std::string& pdf_path_utf8,
    const std::string& job_title_utf8
);

} // namespace swiftnote
