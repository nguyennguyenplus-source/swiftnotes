#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "swiftnote/types.hpp"

namespace swiftnote {

struct LinuxPdfAsyncResult {
    std::string          sha256;
    uint32_t             page_index = 0;
    uint32_t             w = 0;
    uint32_t             h = 0;
    std::vector<uint8_t> bgra;
    bool                 ok = false;
    std::string          error;
};

// Probes a PDF file on disk via Poppler-GLib, returning exact raw bytes and per-page dimensions (in pt).
PdfProbeResult probe_linux_pdf_file(const std::string& pdf_path);

// Renders a single PDF page from memory into BGRA pixels (Cairo native little-endian ARGB32) with LRU cache.
bool render_linux_pdf_page_bgra(
    const std::string& sha256,
    const uint8_t* pdf_bytes,
    size_t pdf_len,
    uint32_t page_index,
    uint32_t target_width_px,
    uint32_t& out_w,
    uint32_t& out_h,
    std::vector<uint8_t>& out_bgra,
    std::string* out_error = nullptr
);

// Renders a single PDF page from memory into RGBA pixels (for Blackboard PDF export).
bool render_linux_pdf_page_rgba(
    const std::string& sha256,
    const uint8_t* pdf_bytes,
    size_t pdf_len,
    uint32_t page_index,
    uint32_t target_width_px,
    uint32_t& out_w,
    uint32_t& out_h,
    std::vector<uint8_t>& out_rgba
);

// Non-blocking background PDF page rasterizer for smooth 60–240Hz scrolling.
void request_linux_pdf_page_async(
    const std::string& sha256,
    const uint8_t* pdf_bytes,
    size_t pdf_len,
    uint32_t page_index,
    uint32_t target_width_px,
    std::function<void()> on_ready
);

void drain_linux_pdf_async_results(std::vector<LinuxPdfAsyncResult>& out_results);
void clear_linux_pdf_cache();
void shutdown_linux_pdf_worker();

} // namespace swiftnote
