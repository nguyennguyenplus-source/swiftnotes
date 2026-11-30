#include "platform/linux/linux_pdf.hpp"

#include <cairo.h>
#include <glib.h>
#include <poppler.h>

#include <algorithm>
#include <cmath>
#include <condition_variable>
#include <cstring>
#include <deque>
#include <fstream>
#include <list>
#include <mutex>
#include <thread>
#include <unordered_map>
#include <unordered_set>

namespace swiftnote {

namespace {

constexpr size_t kMaxPdfLruEntries = 8;

struct PdfCacheEntry {
    std::string          key;
    uint32_t             w = 0;
    uint32_t             h = 0;
    std::vector<uint8_t> bgra;
};

std::mutex g_cache_mu;
std::list<PdfCacheEntry> g_cache_lru;
std::unordered_map<std::string, std::list<PdfCacheEntry>::iterator> g_cache_map;

std::string make_cache_key(const std::string& sha, uint32_t page_idx, uint32_t bucket_w) {
    return sha + "#" + std::to_string(page_idx) + "@" + std::to_string(bucket_w);
}

uint32_t bucket_width(uint32_t w) noexcept {
    const uint32_t clamped = std::clamp<uint32_t>(w, 128u, 3200u);
    return ((clamped + 127u) / 128u) * 128u;
}

bool render_poppler_bgra_uncached(
    const uint8_t* pdf_bytes,
    size_t pdf_len,
    uint32_t page_index,
    uint32_t target_w,
    uint32_t& out_w,
    uint32_t& out_h,
    std::vector<uint8_t>& out_bgra,
    std::string* out_error
) {
    if (!pdf_bytes || pdf_len == 0) {
        if (out_error) *out_error = "Empty PDF buffer";
        return false;
    }

    GBytes* gbytes = g_bytes_new(pdf_bytes, static_cast<gsize>(pdf_len));
    if (!gbytes) {
        if (out_error) *out_error = "Failed to allocate GBytes";
        return false;
    }

    GError* gerr = nullptr;
    PopplerDocument* doc = poppler_document_new_from_bytes(gbytes, nullptr, &gerr);
    g_bytes_unref(gbytes);
    if (!doc) {
        if (out_error) {
            *out_error = gerr && gerr->message ? std::string(gerr->message) : "Invalid PDF document";
        }
        if (gerr) g_error_free(gerr);
        return false;
    }

    const int total_pages = poppler_document_get_n_pages(doc);
    if (total_pages <= 0 || static_cast<int>(page_index) >= total_pages) {
        g_object_unref(doc);
        if (out_error) *out_error = "PDF page index out of range";
        return false;
    }

    PopplerPage* page = poppler_document_get_page(doc, static_cast<int>(page_index));
    if (!page) {
        g_object_unref(doc);
        if (out_error) *out_error = "Failed to open PDF page";
        return false;
    }

    double pw_pt = 595.28;
    double ph_pt = 841.89;
    poppler_page_get_size(page, &pw_pt, &ph_pt);
    if (pw_pt < 1.0) pw_pt = 595.28;
    if (ph_pt < 1.0) ph_pt = 841.89;

    const double scale = static_cast<double>(target_w) / pw_pt;
    const uint32_t w = std::max<uint32_t>(1u, static_cast<uint32_t>(std::lround(pw_pt * scale)));
    const uint32_t h = std::max<uint32_t>(1u, static_cast<uint32_t>(std::lround(ph_pt * scale)));

    cairo_surface_t* surf = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, static_cast<int>(w), static_cast<int>(h));
    if (cairo_surface_status(surf) != CAIRO_STATUS_SUCCESS) {
        cairo_surface_destroy(surf);
        g_object_unref(page);
        g_object_unref(doc);
        if (out_error) *out_error = "Cairo surface allocation failed";
        return false;
    }

    cairo_t* cr = cairo_create(surf);
    cairo_set_source_rgb(cr, 1.0, 1.0, 1.0);
    cairo_paint(cr);
    cairo_scale(cr, scale, scale);
    poppler_page_render(page, cr);
    cairo_destroy(cr);
    cairo_surface_flush(surf);

    const int stride = cairo_image_surface_get_stride(surf);
    const unsigned char* src = cairo_image_surface_get_data(surf);
    out_w = w;
    out_h = h;
    out_bgra.resize(static_cast<size_t>(w) * static_cast<size_t>(h) * 4u);
    for (uint32_t y = 0; y < h; ++y) {
        std::memcpy(
            out_bgra.data() + static_cast<size_t>(y) * w * 4u,
            src + static_cast<size_t>(y) * static_cast<size_t>(stride),
            static_cast<size_t>(w) * 4u
        );
    }

    cairo_surface_destroy(surf);
    g_object_unref(page);
    g_object_unref(doc);
    return true;
}

struct AsyncPdfJob {
    std::string           sha256;
    std::vector<uint8_t>  pdf_bytes;
    uint32_t              page_index = 0;
    uint32_t              target_w = 1024;
    std::function<void()> on_ready;
};

std::mutex g_worker_mu;
std::condition_variable g_worker_cv;
std::deque<AsyncPdfJob> g_worker_queue;
std::unordered_set<std::string> g_worker_inflight;
std::vector<LinuxPdfAsyncResult> g_worker_results;
std::thread g_worker_thread;
bool g_worker_running = false;

void worker_loop() {
    while (true) {
        AsyncPdfJob job{};
        std::string key;
        {
            std::unique_lock<std::mutex> lk(g_worker_mu);
            g_worker_cv.wait(lk, []() { return !g_worker_running || !g_worker_queue.empty(); });
            if (!g_worker_running && g_worker_queue.empty()) {
                return;
            }
            job = std::move(g_worker_queue.front());
            g_worker_queue.pop_front();
            key = make_cache_key(job.sha256, job.page_index, bucket_width(job.target_w));
        }

        LinuxPdfAsyncResult res{};
        res.sha256 = job.sha256;
        res.page_index = job.page_index;
        res.ok = render_linux_pdf_page_bgra(
            job.sha256,
            job.pdf_bytes.data(),
            job.pdf_bytes.size(),
            job.page_index,
            job.target_w,
            res.w,
            res.h,
            res.bgra,
            &res.error
        );

        auto cb = std::move(job.on_ready);
        {
            std::lock_guard<std::mutex> lk(g_worker_mu);
            g_worker_inflight.erase(key);
            g_worker_results.push_back(std::move(res));
        }
        if (cb) cb();
    }
}

} // namespace

PdfProbeResult probe_linux_pdf_file(const std::string& pdf_path) {
    PdfProbeResult out{};
    std::ifstream f(pdf_path, std::ios::binary | std::ios::ate);
    if (!f) {
        out.error = "Unable to open PDF file";
        return out;
    }
    const std::streamsize sz = f.tellg();
    if (sz <= 0 || sz > 256 * 1024 * 1024) {
        out.error = "Invalid or oversized PDF file";
        return out;
    }
    f.seekg(0, std::ios::beg);
    out.pdf_bytes.resize(static_cast<size_t>(sz));
    if (!f.read(reinterpret_cast<char*>(out.pdf_bytes.data()), sz)) {
        out.pdf_bytes.clear();
        out.error = "Failed to read PDF file";
        return out;
    }

    GBytes* gbytes = g_bytes_new(out.pdf_bytes.data(), static_cast<gsize>(out.pdf_bytes.size()));
    GError* gerr = nullptr;
    PopplerDocument* doc = poppler_document_new_from_bytes(gbytes, nullptr, &gerr);
    g_bytes_unref(gbytes);
    if (!doc) {
        out.pdf_bytes.clear();
        out.error = (gerr && gerr->message) ? std::string(gerr->message) : "Corrupt or unsupported PDF";
        if (gerr) g_error_free(gerr);
        return out;
    }

    const int n = poppler_document_get_n_pages(doc);
    if (n <= 0) {
        g_object_unref(doc);
        out.pdf_bytes.clear();
        out.error = "PDF contains 0 pages";
        return out;
    }

    out.pages.reserve(static_cast<size_t>(n));
    for (int i = 0; i < n; ++i) {
        PopplerPage* page = poppler_document_get_page(doc, i);
        double w = 595.28;
        double h = 841.89;
        if (page) {
            poppler_page_get_size(page, &w, &h);
            g_object_unref(page);
        }
        out.pages.push_back({w, h});
    }
    g_object_unref(doc);
    return out;
}

bool render_linux_pdf_page_bgra(
    const std::string& sha256,
    const uint8_t* pdf_bytes,
    size_t pdf_len,
    uint32_t page_index,
    uint32_t target_width_px,
    uint32_t& out_w,
    uint32_t& out_h,
    std::vector<uint8_t>& out_bgra,
    std::string* out_error
) {
    const uint32_t bw = bucket_width(target_width_px);
    const std::string key = make_cache_key(sha256, page_index, bw);

    {
        std::lock_guard<std::mutex> lk(g_cache_mu);
        auto it = g_cache_map.find(key);
        if (it != g_cache_map.end()) {
            g_cache_lru.splice(g_cache_lru.begin(), g_cache_lru, it->second);
            out_w = it->second->w;
            out_h = it->second->h;
            out_bgra = it->second->bgra;
            return true;
        }
    }

    if (!render_poppler_bgra_uncached(pdf_bytes, pdf_len, page_index, bw, out_w, out_h, out_bgra, out_error)) {
        return false;
    }

    {
        std::lock_guard<std::mutex> lk(g_cache_mu);
        auto it = g_cache_map.find(key);
        if (it != g_cache_map.end()) {
            g_cache_lru.erase(it->second);
            g_cache_map.erase(it);
        }
        g_cache_lru.push_front({key, out_w, out_h, out_bgra});
        g_cache_map[key] = g_cache_lru.begin();
        while (g_cache_lru.size() > kMaxPdfLruEntries) {
            g_cache_map.erase(g_cache_lru.back().key);
            g_cache_lru.pop_back();
        }
    }
    return true;
}

bool render_linux_pdf_page_rgba(
    const std::string& sha256,
    const uint8_t* pdf_bytes,
    size_t pdf_len,
    uint32_t page_index,
    uint32_t target_width_px,
    uint32_t& out_w,
    uint32_t& out_h,
    std::vector<uint8_t>& out_rgba
) {
    std::vector<uint8_t> bgra;
    if (!render_linux_pdf_page_bgra(sha256, pdf_bytes, pdf_len, page_index, target_width_px, out_w, out_h, bgra)) {
        return false;
    }
    out_rgba.resize(bgra.size());
    for (size_t i = 0; i + 3 < bgra.size(); i += 4) {
        out_rgba[i + 0] = bgra[i + 2];
        out_rgba[i + 1] = bgra[i + 1];
        out_rgba[i + 2] = bgra[i + 0];
        out_rgba[i + 3] = bgra[i + 3];
    }
    return true;
}

void request_linux_pdf_page_async(
    const std::string& sha256,
    const uint8_t* pdf_bytes,
    size_t pdf_len,
    uint32_t page_index,
    uint32_t target_width_px,
    std::function<void()> on_ready
) {
    if (!pdf_bytes || pdf_len == 0) return;
    const uint32_t bw = bucket_width(target_width_px);
    const std::string key = make_cache_key(sha256, page_index, bw);

    std::lock_guard<std::mutex> lk(g_worker_mu);
    if (g_worker_inflight.count(key) > 0) return;
    if (!g_worker_running) {
        g_worker_running = true;
        g_worker_thread = std::thread(worker_loop);
    }
    while (g_worker_queue.size() >= 16) {
        const auto& drop = g_worker_queue.front();
        g_worker_inflight.erase(make_cache_key(drop.sha256, drop.page_index, bucket_width(drop.target_w)));
        g_worker_queue.pop_front();
    }
    g_worker_inflight.insert(key);
    AsyncPdfJob job{};
    job.sha256 = sha256;
    job.pdf_bytes.assign(pdf_bytes, pdf_bytes + pdf_len);
    job.page_index = page_index;
    job.target_w = bw;
    job.on_ready = std::move(on_ready);
    g_worker_queue.push_back(std::move(job));
    g_worker_cv.notify_one();
}

void drain_linux_pdf_async_results(std::vector<LinuxPdfAsyncResult>& out_results) {
    std::lock_guard<std::mutex> lk(g_worker_mu);
    if (g_worker_results.empty()) return;
    out_results.insert(
        out_results.end(),
        std::make_move_iterator(g_worker_results.begin()),
        std::make_move_iterator(g_worker_results.end())
    );
    g_worker_results.clear();
}

void clear_linux_pdf_cache() {
    std::lock_guard<std::mutex> lk(g_cache_mu);
    g_cache_lru.clear();
    g_cache_map.clear();
}

void shutdown_linux_pdf_worker() {
    {
        std::lock_guard<std::mutex> lk(g_worker_mu);
        if (!g_worker_running) return;
        g_worker_running = false;
        g_worker_queue.clear();
        g_worker_inflight.clear();
    }
    g_worker_cv.notify_all();
    if (g_worker_thread.joinable()) {
        g_worker_thread.join();
    }
}

} // namespace swiftnote
