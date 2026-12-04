#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "swiftnote/types.hpp"

namespace swiftnote {

struct LinuxPdfCrop {
    double u0 = 0.0;
    double v0 = 0.0;
    double u1 = 1.0;
    double v1 = 1.0;

    [[nodiscard]] bool is_full_page() const noexcept {
        return u0 <= 1e-4 && v0 <= 1e-4 && u1 >= (1.0 - 1e-4) && v1 >= (1.0 - 1e-4);
    }

    [[nodiscard]] LinuxPdfCrop sanitized() const noexcept {
        const double lo_u = std::clamp(std::min(u0, u1), 0.0, 0.99);
        const double lo_v = std::clamp(std::min(v0, v1), 0.0, 0.99);
        const double hi_u = std::clamp(std::max(u0, u1), lo_u + 0.01, 1.0);
        const double hi_v = std::clamp(std::max(v0, v1), lo_v + 0.01, 1.0);
        return {lo_u, lo_v, hi_u, hi_v};
    }

    [[nodiscard]] bool covers(const LinuxPdfCrop& inner, double eps = 1e-3) const noexcept {
        return u0 <= (inner.u0 + eps) && v0 <= (inner.v0 + eps) &&
               u1 >= (inner.u1 - eps) && v1 >= (inner.v1 - eps);
    }

    [[nodiscard]] bool overlaps(const LinuxPdfCrop& other) const noexcept {
        return u0 < other.u1 && u1 > other.u0 && v0 < other.v1 && v1 > other.v0;
    }
};

struct LinuxPdfAsyncResult {
    std::string          sha256;
    uint32_t             page_index = 0;
    uint32_t             target_w = 0;
    bool                 is_detail = false;
    LinuxPdfCrop         crop{};
    uint32_t             effective_page_w = 0;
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

// Renders a high-resolution sub-rectangle (`crop`) of a PDF page at `effective_page_width_px`.
bool render_linux_pdf_page_crop_bgra(
    const std::string& sha256,
    const uint8_t* pdf_bytes,
    size_t pdf_len,
    uint32_t page_index,
    uint32_t effective_page_width_px,
    const LinuxPdfCrop& crop,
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

// Non-blocking viewport-clipped HD detail rasterizer (Latest-Wins per page).
void request_linux_pdf_page_crop_async(
    const std::string& sha256,
    const uint8_t* pdf_bytes,
    size_t pdf_len,
    uint32_t page_index,
    uint32_t effective_page_width_px,
    const LinuxPdfCrop& crop,
    std::function<void()> on_ready
);

void drain_linux_pdf_async_results(std::vector<LinuxPdfAsyncResult>& out_results);
void clear_linux_pdf_cache();
void shutdown_linux_pdf_worker();

} // namespace swiftnote
