#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "swiftnote/types.hpp"

namespace swiftnote {

// Normalized PDF page sub-rectangle in [0.0, 1.0] page coordinates (origin top-left).
struct PdfSourceCrop {
    double u0 = 0.0;
    double v0 = 0.0;
    double u1 = 1.0;
    double v1 = 1.0;

    [[nodiscard]] bool is_full_page() const noexcept {
        return u0 <= 1e-4 && v0 <= 1e-4 && u1 >= (1.0 - 1e-4) && v1 >= (1.0 - 1e-4);
    }

    [[nodiscard]] PdfSourceCrop sanitized() const noexcept {
        const double lo_u = std::clamp(std::min(u0, u1), 0.0, 0.99);
        const double lo_v = std::clamp(std::min(v0, v1), 0.0, 0.99);
        const double hi_u = std::clamp(std::max(u0, u1), lo_u + 0.01, 1.0);
        const double hi_v = std::clamp(std::max(v0, v1), lo_v + 0.01, 1.0);
        return {lo_u, lo_v, hi_u, hi_v};
    }

    [[nodiscard]] bool covers(const PdfSourceCrop& inner, double eps = 1e-3) const noexcept {
        return u0 <= (inner.u0 + eps) && v0 <= (inner.v0 + eps) &&
               u1 >= (inner.u1 - eps) && v1 >= (inner.v1 - eps);
    }

    [[nodiscard]] bool overlaps(const PdfSourceCrop& other) const noexcept {
        return u0 < other.u1 && u1 > other.u0 && v0 < other.v1 && v1 > other.v0;
    }
};

// Reads a PDF file once (UTF-8 & long-path > 260 safe via CreateFileW) and probes ALL page
// dimensions in PDF points without rendering pixels. Returns both page metadata and raw bytes
// (so the caller never reads disk twice), or a clear diagnostic error string on failure.
PdfProbeResult probe_win32_pdf_file(const std::string& path_utf8);

// Lazily renders a SINGLE page from an in-memory PDF (cached by `sha256_key` on a dedicated
// sleeping MTA worker thread) directly into top-down 32-bit BGRA pixels (no PNG encode/decode!).
// Populates `out_error` (when non-null) on any failure instead of failing silently.
bool render_win32_pdf_page_bgra(
    const std::string& sha256_key,
    const uint8_t* pdf_bytes,
    size_t pdf_len,
    uint32_t page_index,
    uint32_t target_width_px,
    uint32_t& out_w,
    uint32_t& out_h,
    std::vector<uint8_t>& out_bgra,
    std::string* out_error = nullptr
);

// Renders a high-resolution sub-rectangle (`crop`) of a single PDF page at `effective_page_width_px`
// equivalent full-page density using WinRT PdfPageRenderOptions::SourceRect.
bool render_win32_pdf_page_crop_bgra(
    const std::string& sha256_key,
    const uint8_t* pdf_bytes,
    size_t pdf_len,
    uint32_t page_index,
    uint32_t effective_page_width_px,
    const PdfSourceCrop& crop,
    uint32_t& out_w,
    uint32_t& out_h,
    std::vector<uint8_t>& out_bgra,
    std::string* out_error = nullptr
);

// Non-blocking async PDF page rasterization result uploaded in Phase 1 strictly before begin_frame().
struct PdfAsyncPageResult {
    std::string          cache_key; // "<sha256>#<page_index>"
    uint32_t             target_w = 0;
    bool                 is_detail = false;
    PdfSourceCrop        crop{};
    uint32_t             effective_page_w = 0;
    uint32_t             w = 0;
    uint32_t             h = 0;
    std::vector<uint8_t> bgra;
    std::string          error;
    bool                 ok = false;
};

// Enqueues a non-blocking background WinRT PDF page render (0ms UI stall, owns safe PDF copy)
// and posts `notify_msg` to `notify_hwnd` when ready for Phase 1 GPU upload.
void request_win32_pdf_page_async(
    const std::string& sha256_key,
    const uint8_t* pdf_bytes,
    size_t pdf_len,
    uint32_t page_index,
    uint32_t target_width_px,
    void* notify_hwnd,
    uint32_t notify_msg
);

// Enqueues a non-blocking viewport-clipped HD detail render (Latest-Wins per page).
void request_win32_pdf_page_crop_async(
    const std::string& sha256_key,
    const uint8_t* pdf_bytes,
    size_t pdf_len,
    uint32_t page_index,
    uint32_t effective_page_width_px,
    const PdfSourceCrop& crop,
    void* notify_hwnd,
    uint32_t notify_msg
);

// Drains completed async PDF page bitmaps for Phase 1 GPU upload (must be called on UI thread).
void drain_win32_pdf_async_results(std::vector<PdfAsyncPageResult>& out_results);

// Releases the cached WinRT PdfDocument handle (called when switching documents).
void clear_win32_pdf_cache();

// Explicitly stops and joins the WinRT MTA worker thread BEFORE CoUninitialize() / process exit,
// eliminating CRT atexit shutdown deadlocks.
void shutdown_win32_pdf_worker();

// Companion PDF rasterizer for Xournal++ (.xopp) import with explicit error reporting.
PdfRenderBatchResult render_win32_pdf_file(const std::string& path_utf8, uint32_t target_width_px = 1640);

// Fast zero-zlib 32-bit BGRA / 24-bit BGR BMP unpacker with overflow & compression guards.
bool unpack_win32_bmp_to_bgra(
    const std::vector<uint8_t>& bmp,
    uint32_t& out_w,
    uint32_t& out_h,
    std::vector<uint8_t>& out_bgra
);

} // namespace swiftnote
