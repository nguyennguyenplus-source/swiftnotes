#include "platform/win32/win32_print.hpp"
#include "platform/win32/win32_diag.hpp"
#include "platform/win32/win32_pdf.hpp"

#include <commdlg.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

namespace swiftnote {

namespace {

std::wstring utf8_to_wide_local(const std::string& s) {
    if (s.empty()) return {};
    const int needed = MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
    if (needed <= 0) return {};
    std::wstring out(static_cast<size_t>(needed), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), out.data(), needed);
    return out;
}

} // namespace

bool print_win32_pdf_file(
    HWND owner,
    const std::string& pdf_path_utf8,
    const std::string& job_title_utf8
) {
    if (pdf_path_utf8.empty()) return false;

    PdfProbeResult probe = probe_win32_pdf_file(pdf_path_utf8);
    if (!probe.error.empty() || probe.pages.empty() || probe.pdf_bytes.empty()) {
        log_win32_diag(DiagLevel::Error, "PRINT", "PDF probe failed before print: " + probe.error);
        return false;
    }

    const uint32_t total_pages = static_cast<uint32_t>(std::min<size_t>(probe.pages.size(), 65535u));
    PRINTDLGW pd{};
    pd.lStructSize = sizeof(pd);
    pd.hwndOwner = owner;
    pd.Flags = PD_RETURNDC | PD_USEDEVMODECOPIESANDCOLLATE | PD_NOSELECTION;
    pd.nFromPage = 1;
    pd.nToPage = static_cast<WORD>(total_pages);
    pd.nMinPage = 1;
    pd.nMaxPage = static_cast<WORD>(total_pages);
    pd.nCopies = 1;

    if (!PrintDlgW(&pd) || !pd.hDC) {
        if (pd.hDevMode) GlobalFree(pd.hDevMode);
        if (pd.hDevNames) GlobalFree(pd.hDevNames);
        return false; // User cancelled or dialog unavailable
    }

    HDC printer_dc = pd.hDC;
    const bool use_range = (pd.Flags & PD_PAGENUMS) != 0;
    const uint32_t first_page = use_range
        ? std::clamp<uint32_t>(pd.nFromPage, 1u, total_pages)
        : 1u;
    const uint32_t last_page = use_range
        ? std::clamp<uint32_t>(pd.nToPage, first_page, total_pages)
        : total_pages;

    const std::wstring doc_name = utf8_to_wide_local(job_title_utf8.empty() ? "Swift note S" : job_title_utf8);
    DOCINFOW di{};
    di.cbSize = sizeof(di);
    di.lpszDocName = doc_name.c_str();

    bool ok = false;
    if (StartDocW(printer_dc, &di) > 0) {
        const int dev_w = std::max(1, GetDeviceCaps(printer_dc, HORZRES));
        const int dev_h = std::max(1, GetDeviceCaps(printer_dc, VERTRES));
        const int dpi_x = std::clamp(GetDeviceCaps(printer_dc, LOGPIXELSX), 72, 300);

        std::vector<uint8_t> bgra;
        char print_sha[64]{};
        std::snprintf(print_sha, sizeof(print_sha), "win32_print_%llu", static_cast<unsigned long long>(GetTickCount64()));

        ok = true;
        for (uint32_t p = first_page; p <= last_page; ++p) {
            const uint32_t idx = p - 1u;
            const PdfPageMeta& meta = probe.pages[idx];
            // Target width at printer DPI (capped at 300 DPI / 3200px for crisp ink & bounded RAM)
            const uint32_t desired_w = std::clamp<uint32_t>(
                static_cast<uint32_t>(std::lround((meta.width_pt / 72.0) * static_cast<double>(dpi_x))),
                1200u,
                3200u
            );

            uint32_t rw = 0;
            uint32_t rh = 0;
            std::string err;
            if (!render_win32_pdf_page_bgra(
                    print_sha,
                    probe.pdf_bytes.data(),
                    probe.pdf_bytes.size(),
                    idx,
                    desired_w,
                    rw,
                    rh,
                    bgra,
                    &err
                ) || rw == 0 || rh == 0 || bgra.size() < static_cast<size_t>(rw) * static_cast<size_t>(rh) * 4u) {
                log_win32_diag(DiagLevel::Error, "PRINT", "Failed rasterizing print page: " + err);
                ok = false;
                break;
            }

            if (StartPage(printer_dc) <= 0) {
                ok = false;
                break;
            }

            // Aspect-preserving centered fit onto the printer's printable area
            const double scale_x = static_cast<double>(dev_w) / static_cast<double>(rw);
            const double scale_y = static_cast<double>(dev_h) / static_cast<double>(rh);
            const double scale = std::min(scale_x, scale_y);
            const int dst_w = std::max(1, static_cast<int>(std::lround(static_cast<double>(rw) * scale)));
            const int dst_h = std::max(1, static_cast<int>(std::lround(static_cast<double>(rh) * scale)));
            const int dst_x = (dev_w - dst_w) / 2;
            const int dst_y = (dev_h - dst_h) / 2;

            BITMAPINFO bmi{};
            bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
            bmi.bmiHeader.biWidth = static_cast<LONG>(rw);
            bmi.bmiHeader.biHeight = -static_cast<LONG>(rh); // top-down BGRA
            bmi.bmiHeader.biPlanes = 1;
            bmi.bmiHeader.biBitCount = 32;
            bmi.bmiHeader.biCompression = BI_RGB;

            SetStretchBltMode(printer_dc, HALFTONE);
            StretchDIBits(
                printer_dc,
                dst_x,
                dst_y,
                dst_w,
                dst_h,
                0,
                0,
                static_cast<int>(rw),
                static_cast<int>(rh),
                bgra.data(),
                &bmi,
                DIB_RGB_COLORS,
                SRCCOPY
            );

            if (EndPage(printer_dc) <= 0) {
                ok = false;
                break;
            }
        }

        if (ok) {
            EndDoc(printer_dc);
        } else {
            AbortDoc(printer_dc);
        }
    }

    DeleteDC(printer_dc);
    if (pd.hDevMode) GlobalFree(pd.hDevMode);
    if (pd.hDevNames) GlobalFree(pd.hDevNames);
    return ok;
}

} // namespace swiftnote
