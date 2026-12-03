#pragma once

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <string>

namespace swiftnote {

// Opens the native Windows Print Dialog and prints every selected page of `pdf_path_utf8`
// at up to 300 DPI via WinRT Windows.Data.Pdf + GDI Printer DC (0 external DLLs).
[[nodiscard]] bool print_win32_pdf_file(
    HWND owner,
    const std::string& pdf_path_utf8,
    const std::string& job_title_utf8
);

} // namespace swiftnote
