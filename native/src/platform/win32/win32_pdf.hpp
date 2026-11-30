#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "swiftnote/types.hpp"

namespace swiftnote {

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

// Non-blocking async PDF page rasterization result uploaded in Phase 1 strictly before begin_frame().
struct PdfAsyncPageResult {
    std::string          cache_key; // "<sha256>#<page_index>"
    uint32_t             target_w = 0;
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
