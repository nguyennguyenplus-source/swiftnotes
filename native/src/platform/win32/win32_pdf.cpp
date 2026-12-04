#include "win32_pdf.hpp"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <windows.h>

#include <winrt/Windows.Data.Pdf.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Graphics.Imaging.h>
#include <winrt/Windows.Storage.Streams.h>
#include <winrt/Windows.UI.h>

#include <algorithm>
#include <climits>
#include <cmath>
#include <condition_variable>
#include <cstdio>
#include <cstring>
#include <deque>
#include <exception>
#include <limits>
#include <memory>
#include <mutex>
#include <thread>
#include <unordered_map>

namespace swiftnote {

namespace {

constexpr uint64_t kMaxPdfFileBytes = 512ULL * 1024ULL * 1024ULL; // 512 MiB cap

std::wstring utf8_to_wide_pdf(const std::string& s) {
    if (s.empty()) return {};
    int needed = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, s.data(), static_cast<int>(s.size()), nullptr, 0);
    if (needed <= 0) {
        needed = MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
        if (needed <= 0) return {};
    }
    std::wstring out(static_cast<size_t>(needed), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), out.data(), needed);
    return out;
}

std::string wide_to_utf8_pdf(std::wstring_view w) {
    if (w.empty()) return {};
    int needed = WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr);
    if (needed <= 0) return {};
    std::string out(static_cast<size_t>(needed), '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), out.data(), needed, nullptr, nullptr);
    return out;
}

std::wstring to_win32_long_path(const std::wstring& raw_path) {
    if (raw_path.empty()) return {};
    DWORD needed = GetFullPathNameW(raw_path.c_str(), 0, nullptr, nullptr);
    std::wstring full = raw_path;
    if (needed > 0) {
        std::wstring buf(static_cast<size_t>(needed), L'\0');
        DWORD n = GetFullPathNameW(raw_path.c_str(), needed, buf.data(), nullptr);
        if (n > 0 && n < needed) {
            buf.resize(n);
            full = std::move(buf);
        }
    }
    if (full.size() >= 248 && full.rfind(L"\\\\?\\", 0) != 0) {
        if (full.rfind(L"\\\\", 0) == 0) {
            return L"\\\\?\\UNC\\" + full.substr(2);
        }
        return L"\\\\?\\" + full;
    }
    return full;
}

std::string format_win32_error(DWORD err) {
    switch (err) {
    case ERROR_FILE_NOT_FOUND:
        return "File not found";
    case ERROR_PATH_NOT_FOUND:
        return "Directory or path not found";
    case ERROR_ACCESS_DENIED:
        return "Access denied";
    case ERROR_SHARING_VIOLATION:
    case ERROR_LOCK_VIOLATION:
        return "File is locked by another application";
    default: {
        char buf[64]{};
        std::snprintf(buf, sizeof(buf), "Windows I/O error (0x%08lX)", static_cast<unsigned long>(err));
        return buf;
    }
    }
}

std::string format_winrt_hresult(const winrt::hresult_error& ex) {
    const uint32_t code = static_cast<uint32_t>(ex.code().value);
    if (code == 0x80070056u) {
        return "PDF is password-protected (0x80070056)";
    }
    if (code == 0x80070005u) {
        return "Access denied reading PDF (0x80070005)";
    }
    if (code == 0x80070002u || code == 0x80070003u) {
        return "PDF file not found";
    }
    if (code == 0x8007000Eu) {
        return "Out of memory decoding PDF (0x8007000E)";
    }
    std::string msg = wide_to_utf8_pdf(ex.message());
    while (!msg.empty() && (msg.back() == '\r' || msg.back() == '\n' || msg.back() == ' ')) {
        msg.pop_back();
    }
    char hex[32]{};
    std::snprintf(hex, sizeof(hex), "0x%08X", code);
    if (msg.empty()) {
        return std::string("PDF engine error (") + hex + ")";
    }
    return msg + " (" + hex + ")";
}

struct FileHandleGuard {
    HANDLE h = INVALID_HANDLE_VALUE;
    explicit FileHandleGuard(HANDLE handle) noexcept : h(handle) {}
    ~FileHandleGuard() {
        if (h != INVALID_HANDLE_VALUE) {
            CloseHandle(h);
        }
    }
    FileHandleGuard(const FileHandleGuard&) = delete;
    FileHandleGuard& operator=(const FileHandleGuard&) = delete;
};

// RAII WinRT MTA apartment guard: MUST be declared before any WinRT objects in the same scope
// so all COM/WinRT objects release BEFORE winrt::uninit_apartment(), even when exceptions throw!
struct WinRtMtaGuard {
    bool initialized = false;
    WinRtMtaGuard() noexcept {
        try {
            winrt::init_apartment(winrt::apartment_type::multi_threaded);
            initialized = true;
        } catch (...) {
            initialized = false;
        }
    }
    ~WinRtMtaGuard() {
        if (initialized) {
            winrt::uninit_apartment();
        }
    }
    WinRtMtaGuard(const WinRtMtaGuard&) = delete;
    WinRtMtaGuard& operator=(const WinRtMtaGuard&) = delete;
};

bool read_file_bytes_win32(
    const std::string& path_utf8,
    std::vector<uint8_t>& out_bytes,
    std::string& out_error
) {
    out_bytes.clear();
    if (path_utf8.empty()) {
        out_error = "Empty PDF file path";
        return false;
    }
    const std::wstring wpath = to_win32_long_path(utf8_to_wide_pdf(path_utf8));
    if (wpath.empty()) {
        out_error = "Invalid UTF-8 file path";
        return false;
    }

    FileHandleGuard fh(CreateFileW(
        wpath.c_str(),
        GENERIC_READ,
        FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
        nullptr,
        OPEN_EXISTING,
        FILE_ATTRIBUTE_NORMAL | FILE_FLAG_SEQUENTIAL_SCAN,
        nullptr
    ));
    if (fh.h == INVALID_HANDLE_VALUE) {
        out_error = format_win32_error(GetLastError());
        return false;
    }

    LARGE_INTEGER fsize{};
    if (!GetFileSizeEx(fh.h, &fsize) || fsize.QuadPart < 16) {
        out_error = "PDF file is empty or truncated";
        return false;
    }
    if (static_cast<uint64_t>(fsize.QuadPart) > kMaxPdfFileBytes) {
        out_error = "PDF file exceeds 512 MB safety limit";
        return false;
    }

    const size_t total = static_cast<size_t>(fsize.QuadPart);
    out_bytes.resize(total);
    size_t offset = 0;
    while (offset < total) {
        const DWORD chunk = static_cast<DWORD>(std::min<size_t>(total - offset, 8u * 1024u * 1024u));
        DWORD got = 0;
        if (!ReadFile(fh.h, out_bytes.data() + offset, chunk, &got, nullptr)) {
            out_error = format_win32_error(GetLastError());
            out_bytes.clear();
            return false;
        }
        if (got == 0) break;
        offset += static_cast<size_t>(got);
    }
    out_bytes.resize(offset);
    if (out_bytes.size() < 16) {
        out_error = "PDF file is empty or truncated";
        out_bytes.clear();
        return false;
    }
    return true;
}

winrt::Windows::Data::Pdf::PdfDocument load_pdf_doc_from_bytes(const uint8_t* bytes, size_t len) {
    using namespace winrt::Windows::Storage::Streams;
    using namespace winrt::Windows::Data::Pdf;

    InMemoryRandomAccessStream mem{};
    DataWriter writer(mem.GetOutputStreamAt(0));
    constexpr size_t kChunk = 16u * 1024u * 1024u;
    size_t pos = 0;
    while (pos < len) {
        const size_t n = std::min<size_t>(len - pos, kChunk);
        writer.WriteBytes(winrt::array_view<const uint8_t>(bytes + pos, bytes + pos + n));
        pos += n;
    }
    writer.StoreAsync().get();
    writer.FlushAsync().get();
    writer.DetachStream();
    mem.Seek(0);
    return PdfDocument::LoadFromStreamAsync(mem).get();
}

uint32_t read_u32_le(const uint8_t* p) noexcept {
    return static_cast<uint32_t>(p[0]) |
           (static_cast<uint32_t>(p[1]) << 8) |
           (static_cast<uint32_t>(p[2]) << 16) |
           (static_cast<uint32_t>(p[3]) << 24);
}

int32_t read_i32_le(const uint8_t* p) noexcept {
    return static_cast<int32_t>(read_u32_le(p));
}

uint16_t read_u16_le(const uint8_t* p) noexcept {
    return static_cast<uint16_t>(static_cast<uint16_t>(p[0]) | (static_cast<uint16_t>(p[1]) << 8));
}

// Persistent lightweight MTA worker thread holding at most 1 open WinRT PdfDocument.
// Sleeps on condition_variable (0.00% idle CPU), wakes only on PDF probe/cache miss,
// and shuts down cleanly BEFORE CoUninitialize() via shutdown_win32_pdf_worker().
class PdfMtaWorker {
public:
    static PdfMtaWorker& instance() {
        static PdfMtaWorker w;
        return w;
    }

    bool probe_bytes(
        const uint8_t* pdf_bytes,
        size_t pdf_len,
        std::vector<PdfPageMeta>& out_pages,
        std::string& out_error
    ) {
        std::unique_lock<std::mutex> lk(mu_);
        ensure_started();
        req_kind_ = ReqKind::Probe;
        req_sha_.clear();
        req_bytes_ = pdf_bytes;
        req_len_ = pdf_len;
        req_done_ = false;
        req_ok_ = false;
        res_error_.clear();
        res_pages_.clear();
        cv_work_.notify_one();
        cv_done_.wait(lk, [&]() { return req_done_; });
        out_pages = std::move(res_pages_);
        out_error = std::move(res_error_);
        return req_ok_;
    }

    bool render_page(
        const std::string& sha256_key,
        const uint8_t* pdf_bytes,
        size_t pdf_len,
        uint32_t page_index,
        uint32_t target_width_px,
        const PdfSourceCrop& crop,
        uint32_t& out_w,
        uint32_t& out_h,
        std::vector<uint8_t>& out_bgra,
        std::string* out_error
    ) {
        std::unique_lock<std::mutex> lk(mu_);
        ensure_started();
        req_kind_ = ReqKind::Render;
        req_sha_ = sha256_key;
        req_bytes_ = pdf_bytes;
        req_len_ = pdf_len;
        req_page_ = page_index;
        req_target_w_ = target_width_px;
        req_crop_ = crop;
        req_done_ = false;
        req_ok_ = false;
        res_error_.clear();
        cv_work_.notify_one();
        cv_done_.wait(lk, [&]() { return req_done_; });
        if (req_ok_) {
            out_w = res_w_;
            out_h = res_h_;
            out_bgra = std::move(res_bgra_);
        } else if (out_error) {
            *out_error = res_error_;
        }
        return req_ok_;
    }

    void request_async(
        const std::string& sha256_key,
        const uint8_t* pdf_bytes,
        size_t pdf_len,
        uint32_t page_index,
        uint32_t target_width_px,
        bool is_detail,
        const PdfSourceCrop& raw_crop,
        void* notify_hwnd,
        uint32_t notify_msg
    ) {
        if (sha256_key.empty() || !pdf_bytes || pdf_len < 16) return;
        const std::string key = sha256_key + "#" + std::to_string(page_index);
        const PdfSourceCrop crop = is_detail ? raw_crop.sanitized() : PdfSourceCrop{};
        auto crops_close = [](const PdfSourceCrop& a, const PdfSourceCrop& b) noexcept {
            return std::abs(a.u0 - b.u0) < 1e-3 && std::abs(a.v0 - b.v0) < 1e-3 &&
                   std::abs(a.u1 - b.u1) < 1e-3 && std::abs(a.v1 - b.v1) < 1e-3;
        };

        std::unique_lock<std::mutex> lk(mu_);
        ensure_started();

        if (in_flight_async_key_ == key && in_flight_async_detail_ == is_detail &&
            in_flight_async_w_ == target_width_px &&
            (!is_detail || crops_close(in_flight_async_crop_, crop))) {
            return;
        }
        for (auto it = async_queue_.begin(); it != async_queue_.end(); ++it) {
            if (it->cache_key == key && it->is_detail == is_detail) {
                if (is_detail) {
                    // Latest-Wins coalescing for HD detail crops: keep only the newest viewport crop!
                    AsyncRenderJob updated = std::move(*it);
                    async_queue_.erase(it);
                    updated.target_w = target_width_px;
                    updated.crop = crop;
                    updated.notify_hwnd = notify_hwnd;
                    updated.notify_msg = notify_msg;
                    async_queue_.push_back(std::move(updated));
                    cv_work_.notify_one();
                    return;
                }
                if (it->target_w >= target_width_px) {
                    return;
                }
                AsyncRenderJob upgraded = std::move(*it);
                async_queue_.erase(it);
                upgraded.target_w = target_width_px;
                upgraded.notify_hwnd = notify_hwnd;
                upgraded.notify_msg = notify_msg;
                async_queue_.push_back(std::move(upgraded));
                cv_work_.notify_one();
                return;
            }
        }

        // Zero-copy fast path: once WinRT PdfDocument is already open for `sha256_key` on the
        // worker thread, never retain a duplicate 50+ MB PDF byte vector in `owned_pdfs_`!
        std::shared_ptr<const std::vector<uint8_t>> owned;
        if (loaded_doc_sha_ != sha256_key) {
            auto it = owned_pdfs_.find(sha256_key);
            if (it != owned_pdfs_.end()) {
                owned = it->second;
            } else {
                owned_pdfs_.clear();
                auto buf = std::make_shared<std::vector<uint8_t>>(pdf_bytes, pdf_bytes + pdf_len);
                owned = buf;
                owned_pdfs_.emplace(sha256_key, std::move(buf));
            }
        }

        while (async_queue_.size() >= 4) {
            async_queue_.pop_front();
        }
        async_queue_.push_back(AsyncRenderJob{
            sha256_key,
            std::move(owned),
            key,
            page_index,
            target_width_px,
            is_detail,
            crop,
            notify_hwnd,
            notify_msg,
        });
        cv_work_.notify_one();
    }

    void drain_async_results(std::vector<PdfAsyncPageResult>& out_results) {
        std::unique_lock<std::mutex> lk(mu_);
        if (async_results_.empty()) return;
        out_results.insert(
            out_results.end(),
            std::make_move_iterator(async_results_.begin()),
            std::make_move_iterator(async_results_.end())
        );
        async_results_.clear();
    }

    void clear_cache() {
        std::unique_lock<std::mutex> lk(mu_);
        async_queue_.clear();
        async_results_.clear();
        owned_pdfs_.clear();
        loaded_doc_sha_.clear();
        if (!started_) return;
        req_kind_ = ReqKind::Clear;
        req_done_ = false;
        cv_work_.notify_one();
        cv_done_.wait(lk, [&]() { return req_done_; });
    }

    void shutdown() {
        {
            std::unique_lock<std::mutex> lk(mu_);
            if (!started_) return;
            shutdown_ = true;
            req_kind_ = ReqKind::Quit;
            cv_work_.notify_one();
        }
        if (thread_.joinable()) {
            thread_.join();
        }
        std::unique_lock<std::mutex> lk(mu_);
        started_ = false;
        shutdown_ = false;
        req_kind_ = ReqKind::None;
    }

    ~PdfMtaWorker() {
        // Safe fallback if caller forgot explicit shutdown_win32_pdf_worker().
        shutdown();
    }

private:
    enum class ReqKind : uint8_t { None, Probe, Render, Clear, Quit };

    struct AsyncRenderJob {
        std::string                                 sha;
        std::shared_ptr<const std::vector<uint8_t>> owned_bytes;
        std::string                                 cache_key;
        uint32_t                                    page_index = 0;
        uint32_t                                    target_w = 1440;
        bool                                        is_detail = false;
        PdfSourceCrop                               crop{};
        void*                                       notify_hwnd = nullptr;
        uint32_t                                    notify_msg = 0;
    };

    void ensure_started() {
        if (started_) return;
        shutdown_ = false;
        started_ = true;
        thread_ = std::thread([this]() { run_loop(); });
    }

    void run_loop() {
        // RAII guard declared FIRST so every WinRT COM object releases strictly BEFORE uninit_apartment()!
        WinRtMtaGuard mta_guard;

        using namespace winrt::Windows::Storage::Streams;
        using namespace winrt::Windows::Data::Pdf;

        std::string cached_sha;
        PdfDocument cached_doc{nullptr};
        std::vector<uint8_t> bmp_scratch;

        auto render_single_page = [&](
            const std::string& sha,
            const uint8_t* bytes,
            size_t len,
            uint32_t page_idx,
            uint32_t target_w,
            bool is_detail,
            const PdfSourceCrop& raw_crop,
            uint32_t& rw,
            uint32_t& rh,
            std::vector<uint8_t>& bgra,
            std::string& err_msg
        ) -> bool {
            if (!cached_doc || cached_sha != sha) {
                cached_doc = nullptr;
                cached_sha.clear();
                if (!bytes || len < 16) {
                    err_msg = "Embedded PDF bytes missing or truncated";
                    return false;
                }
                cached_doc = load_pdf_doc_from_bytes(bytes, len);
                cached_sha = sha;
                // Release temporary PDF byte copy immediately now that WinRT holds the document!
                {
                    std::unique_lock<std::mutex> lk(mu_);
                    loaded_doc_sha_ = sha;
                    owned_pdfs_.erase(sha);
                }
            }
            if (!cached_doc) {
                err_msg = "Failed to open embedded PDF";
                return false;
            }
            if (page_idx >= cached_doc.PageCount()) {
                err_msg = "PDF page index out of range";
                return false;
            }
            PdfPage page = cached_doc.GetPage(page_idx);
            const auto sz = page.Size();
            // WinRT PdfPage.Size() is in 96-DPI DIPs (same coordinate system as PdfPageRenderOptions::SourceRect).
            const double page_dip_w = sz.Width > 1.0 ? static_cast<double>(sz.Width) : (595.28 / 0.75);
            const double page_dip_h = sz.Height > 1.0 ? static_cast<double>(sz.Height) : (841.89 / 0.75);

            PdfPageRenderOptions opts{};
            uint32_t dest_w = 1440u;
            uint32_t dest_h = 2036u;

            if (!is_detail && raw_crop.is_full_page()) {
                constexpr uint64_t kMaxBasePixels = 3'600'000ULL;
                constexpr double kMaxBaseDim = 2560.0;
                const double raw_w = std::clamp<double>(static_cast<double>(target_w), 280.0, 1600.0);
                const double raw_h = raw_w * (page_dip_h / page_dip_w);
                double down = 1.0;
                if (raw_h > kMaxBaseDim) {
                    down = std::min(down, kMaxBaseDim / raw_h);
                }
                const double area = raw_w * raw_h;
                if (area * down * down > static_cast<double>(kMaxBasePixels)) {
                    down = std::min(down, std::sqrt(static_cast<double>(kMaxBasePixels) / area));
                }
                dest_w = std::max<uint32_t>(64u, static_cast<uint32_t>(std::lround(raw_w * down)));
                dest_h = std::max<uint32_t>(64u, static_cast<uint32_t>(std::lround(raw_h * down)));
            } else {
                constexpr uint64_t kMaxDetailPixels = 5'200'000ULL;
                constexpr double kMaxDetailDim = 3200.0;
                const PdfSourceCrop sc = raw_crop.sanitized();
                const double eff_w = std::clamp<double>(static_cast<double>(target_w), 280.0, 16384.0);
                const double scale_px_per_dip = eff_w / page_dip_w;
                const double crop_dip_w = (sc.u1 - sc.u0) * page_dip_w;
                const double crop_dip_h = (sc.v1 - sc.v0) * page_dip_h;
                const double raw_w = crop_dip_w * scale_px_per_dip;
                const double raw_h = crop_dip_h * scale_px_per_dip;
                double down = 1.0;
                if (raw_w > kMaxDetailDim) {
                    down = std::min(down, kMaxDetailDim / raw_w);
                }
                if (raw_h > kMaxDetailDim) {
                    down = std::min(down, kMaxDetailDim / raw_h);
                }
                const double area = raw_w * raw_h;
                if (area * down * down > static_cast<double>(kMaxDetailPixels)) {
                    down = std::min(down, std::sqrt(static_cast<double>(kMaxDetailPixels) / area));
                }
                dest_w = std::max<uint32_t>(64u, static_cast<uint32_t>(std::lround(raw_w * down)));
                dest_h = std::max<uint32_t>(64u, static_cast<uint32_t>(std::lround(raw_h * down)));
                if (!sc.is_full_page()) {
                    opts.SourceRect(winrt::Windows::Foundation::Rect{
                        static_cast<float>(sc.u0 * page_dip_w),
                        static_cast<float>(sc.v0 * page_dip_h),
                        static_cast<float>(crop_dip_w),
                        static_cast<float>(crop_dip_h)
                    });
                }
            }

            opts.DestinationWidth(dest_w);
            opts.DestinationHeight(dest_h);
            opts.IsIgnoringHighContrast(true);
            opts.BackgroundColor(winrt::Windows::UI::Color{255, 255, 255, 255});
            opts.BitmapEncoderId(winrt::Windows::Graphics::Imaging::BitmapEncoder::BmpEncoderId());

            InMemoryRandomAccessStream out_stream{};
            page.RenderToStreamAsync(out_stream, opts).get();
            const uint64_t byte_len = out_stream.Size();
            bool ok = false;
            if (byte_len < 54 || byte_len >= 80ULL * 1024ULL * 1024ULL) {
                err_msg = "Rendered PDF bitmap size out of bounds";
            } else {
                DataReader reader(out_stream.GetInputStreamAt(0));
                reader.LoadAsync(static_cast<uint32_t>(byte_len)).get();
                bmp_scratch.resize(static_cast<size_t>(byte_len));
                reader.ReadBytes(winrt::array_view<uint8_t>(bmp_scratch));
                ok = unpack_win32_bmp_to_bgra(bmp_scratch, rw, rh, bgra);
                if (!ok) {
                    err_msg = "Failed to unpack WinRT PDF bitmap";
                }
                std::vector<uint8_t>().swap(bmp_scratch);
            }
            out_stream.Close();
            page.Close();
            return ok;
        };

        for (;;) {
            ReqKind kind = ReqKind::None;
            std::string sha;
            const uint8_t* bytes = nullptr;
            size_t len = 0;
            uint32_t page_idx = 0;
            uint32_t target_w = 1440;
            PdfSourceCrop sync_crop{};
            bool has_async = false;
            AsyncRenderJob async_job{};

            {
                std::unique_lock<std::mutex> lk(mu_);
                cv_work_.wait(lk, [&]() {
                    return req_kind_ != ReqKind::None || !async_queue_.empty() || shutdown_;
                });
                if (shutdown_ || req_kind_ == ReqKind::Quit) break;
                if (req_kind_ != ReqKind::None) {
                    kind = req_kind_;
                    req_kind_ = ReqKind::None;
                    sha = req_sha_;
                    bytes = req_bytes_;
                    len = req_len_;
                    page_idx = req_page_;
                    target_w = req_target_w_;
                    sync_crop = req_crop_;
                } else if (!async_queue_.empty()) {
                    // LIFO pop so the most recently visible viewport page renders first!
                    async_job = std::move(async_queue_.back());
                    async_queue_.pop_back();
                    in_flight_async_key_ = async_job.cache_key;
                    in_flight_async_w_ = async_job.target_w;
                    in_flight_async_detail_ = async_job.is_detail;
                    in_flight_async_crop_ = async_job.crop;
                    has_async = true;
                }
            }

            if (has_async) {
                PdfAsyncPageResult res{};
                res.cache_key = async_job.cache_key;
                res.target_w = async_job.target_w;
                res.is_detail = async_job.is_detail;
                res.crop = async_job.crop;
                res.effective_page_w = async_job.target_w;
                if (!mta_guard.initialized) {
                    res.ok = false;
                    res.error = "Windows WinRT MTA initialization failed";
                } else {
                    try {
                        res.ok = render_single_page(
                            async_job.sha,
                            async_job.owned_bytes ? async_job.owned_bytes->data() : nullptr,
                            async_job.owned_bytes ? async_job.owned_bytes->size() : 0,
                            async_job.page_index,
                            async_job.target_w,
                            async_job.is_detail,
                            async_job.crop,
                            res.w,
                            res.h,
                            res.bgra,
                            res.error
                        );
                    } catch (const winrt::hresult_error& ex) {
                        res.ok = false;
                        res.error = format_winrt_hresult(ex);
                    } catch (const std::exception& ex) {
                        res.ok = false;
                        res.error = ex.what();
                    } catch (...) {
                        res.ok = false;
                        res.error = "Unknown WinRT PDF async rendering error";
                    }
                }
                void* notify_hwnd = async_job.notify_hwnd;
                uint32_t notify_msg = async_job.notify_msg;
                {
                    std::unique_lock<std::mutex> lk(mu_);
                    in_flight_async_key_.clear();
                    in_flight_async_w_ = 0;
                    in_flight_async_detail_ = false;
                    in_flight_async_crop_ = {};
                    if (!shutdown_) {
                        // Coalesce un-drained results for the same page+kind so stale bitmaps never pile up in RAM.
                        bool replaced = false;
                        for (auto& existing : async_results_) {
                            if (existing.cache_key == res.cache_key && existing.is_detail == res.is_detail) {
                                existing = std::move(res);
                                replaced = true;
                                break;
                            }
                        }
                        if (!replaced) {
                            async_results_.push_back(std::move(res));
                        }
                    }
                }
                if (notify_hwnd && notify_msg != 0) {
                    PostMessageW(static_cast<HWND>(notify_hwnd), notify_msg, 0, 0);
                }
                continue;
            }

            if (kind == ReqKind::Clear) {
                cached_doc = nullptr;
                cached_sha.clear();
                std::vector<uint8_t>().swap(bmp_scratch);
                std::unique_lock<std::mutex> lk(mu_);
                req_done_ = true;
                cv_done_.notify_one();
                continue;
            }

            if (!mta_guard.initialized) {
                std::unique_lock<std::mutex> lk(mu_);
                req_ok_ = false;
                res_error_ = "Windows WinRT MTA initialization failed";
                req_done_ = true;
                cv_done_.notify_one();
                continue;
            }

            bool ok = false;
            std::string err_msg;
            uint32_t rw = 0, rh = 0;
            std::vector<uint8_t> bgra;
            std::vector<PdfPageMeta> probed_pages;

            try {
                if (kind == ReqKind::Probe) {
                    if (!bytes || len < 16) {
                        err_msg = "PDF buffer is empty or truncated";
                    } else {
                        PdfDocument doc = load_pdf_doc_from_bytes(bytes, len);
                        const uint32_t total = doc.PageCount();
                        if (total == 0) {
                            err_msg = "PDF contains 0 pages";
                        } else {
                            probed_pages.reserve(total);
                            for (uint32_t i = 0; i < total; ++i) {
                                PdfPage p = doc.GetPage(i);
                                // WinRT PdfPage.Size() is in 96-DPI DIPs; convert to exact 72-DPI PDF points (* 0.75).
                                const auto sz = p.Size();
                                probed_pages.push_back({
                                    sz.Width > 1.0 ? static_cast<double>(sz.Width) * 0.75 : 595.28,
                                    sz.Height > 1.0 ? static_cast<double>(sz.Height) * 0.75 : 841.89,
                                });
                                p.Close();
                            }
                            ok = true;
                        }
                    }
                } else if (kind == ReqKind::Render) {
                    ok = render_single_page(sha, bytes, len, page_idx, target_w, !sync_crop.is_full_page(), sync_crop, rw, rh, bgra, err_msg);
                }
            } catch (const winrt::hresult_error& ex) {
                ok = false;
                err_msg = format_winrt_hresult(ex);
            } catch (const std::exception& ex) {
                ok = false;
                err_msg = ex.what();
            } catch (...) {
                ok = false;
                err_msg = "Unknown WinRT PDF rendering error";
            }

            {
                std::unique_lock<std::mutex> lk(mu_);
                req_ok_ = ok;
                res_w_ = rw;
                res_h_ = rh;
                res_bgra_ = std::move(bgra);
                res_pages_ = std::move(probed_pages);
                res_error_ = std::move(err_msg);
                req_done_ = true;
                cv_done_.notify_one();
            }
        }

        // Release WinRT document explicitly before mta_guard destructor runs winrt::uninit_apartment().
        cached_doc = nullptr;
    }

    std::mutex               mu_;
    std::condition_variable  cv_work_;
    std::condition_variable  cv_done_;
    std::thread              thread_;
    bool                     started_ = false;
    bool                     shutdown_ = false;
    ReqKind                  req_kind_ = ReqKind::None;
    std::string              req_sha_;
    const uint8_t*           req_bytes_ = nullptr;
    size_t                   req_len_ = 0;
    uint32_t                 req_page_ = 0;
    uint32_t                 req_target_w_ = 1440;
    PdfSourceCrop            req_crop_{};
    bool                     req_done_ = false;
    bool                     req_ok_ = false;
    uint32_t                 res_w_ = 0;
    uint32_t                 res_h_ = 0;
    std::vector<uint8_t>     res_bgra_;
    std::vector<PdfPageMeta> res_pages_;
    std::string              res_error_;
    std::unordered_map<std::string, std::shared_ptr<const std::vector<uint8_t>>> owned_pdfs_;
    std::string                     loaded_doc_sha_;
    std::deque<AsyncRenderJob>      async_queue_;
    std::vector<PdfAsyncPageResult> async_results_;
    std::string                     in_flight_async_key_;
    uint32_t                        in_flight_async_w_ = 0;
    bool                            in_flight_async_detail_ = false;
    PdfSourceCrop                   in_flight_async_crop_{};
};

} // namespace

bool unpack_win32_bmp_to_bgra(
    const std::vector<uint8_t>& bmp,
    uint32_t& out_w,
    uint32_t& out_h,
    std::vector<uint8_t>& out_bgra
) {
    if (bmp.size() < 54 || bmp[0] != 'B' || bmp[1] != 'M') return false;
    const uint32_t pixel_off = read_u32_le(bmp.data() + 10);
    const int32_t raw_w = read_i32_le(bmp.data() + 18);
    const int32_t raw_h = read_i32_le(bmp.data() + 22);
    const uint16_t bpp = read_u16_le(bmp.data() + 28);
    const uint32_t compression = read_u32_le(bmp.data() + 30);

    // Guard against signed integer overflow (-INT32_MIN) and unsupported BMP compressions.
    if (raw_w <= 0 || raw_h == 0 || raw_h == INT32_MIN) return false;
    if (bpp != 32 && bpp != 24) return false;
    if (compression != BI_RGB && !(compression == BI_BITFIELDS && bpp == 32)) return false;

    const bool bottom_up = (raw_h > 0);
    const uint32_t w = static_cast<uint32_t>(raw_w);
    const uint32_t h = static_cast<uint32_t>(bottom_up ? raw_h : -raw_h);
    if (w > 16384u || h > 16384u) return false;

    const size_t src_stride = (bpp == 32)
        ? (static_cast<size_t>(w) * 4u)
        : ((static_cast<size_t>(w) * 3u + 3u) & ~size_t{3});
    if (static_cast<size_t>(pixel_off) > bmp.size()) return false;
    const size_t avail = bmp.size() - static_cast<size_t>(pixel_off);
    if (src_stride == 0 || static_cast<size_t>(h) > avail / src_stride) return false;

    out_w = w;
    out_h = h;
    out_bgra.resize(static_cast<size_t>(w) * static_cast<size_t>(h) * 4u);
    const uint8_t* src_base = bmp.data() + pixel_off;

    for (uint32_t y = 0; y < h; ++y) {
        const uint32_t src_y = bottom_up ? (h - 1 - y) : y;
        const uint8_t* srow = src_base + static_cast<size_t>(src_y) * src_stride;
        uint8_t* drow = out_bgra.data() + static_cast<size_t>(y) * static_cast<size_t>(w) * 4u;
        if (bpp == 32) {
            std::memcpy(drow, srow, static_cast<size_t>(w) * 4u);
            for (uint32_t x = 0; x < w; ++x) {
                drow[x * 4u + 3u] = 0xFF;
            }
        } else {
            for (uint32_t x = 0; x < w; ++x) {
                drow[x * 4u + 0u] = srow[x * 3u + 0u];
                drow[x * 4u + 1u] = srow[x * 3u + 1u];
                drow[x * 4u + 2u] = srow[x * 3u + 2u];
                drow[x * 4u + 3u] = 0xFF;
            }
        }
    }
    return true;
}

PdfProbeResult probe_win32_pdf_file(const std::string& path_utf8) {
    PdfProbeResult out{};
    if (!read_file_bytes_win32(path_utf8, out.pdf_bytes, out.error)) {
        return out;
    }
    if (!PdfMtaWorker::instance().probe_bytes(out.pdf_bytes.data(), out.pdf_bytes.size(), out.pages, out.error)) {
        out.pages.clear();
        out.pdf_bytes.clear();
        if (out.error.empty()) {
            out.error = "Could not decode PDF document";
        }
    }
    return out;
}

bool render_win32_pdf_page_bgra(
    const std::string& sha256_key,
    const uint8_t* pdf_bytes,
    size_t pdf_len,
    uint32_t page_index,
    uint32_t target_width_px,
    uint32_t& out_w,
    uint32_t& out_h,
    std::vector<uint8_t>& out_bgra,
    std::string* out_error
) {
    return PdfMtaWorker::instance().render_page(
        sha256_key, pdf_bytes, pdf_len, page_index, target_width_px, PdfSourceCrop{}, out_w, out_h, out_bgra, out_error
    );
}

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
    std::string* out_error
) {
    return PdfMtaWorker::instance().render_page(
        sha256_key, pdf_bytes, pdf_len, page_index, effective_page_width_px, crop, out_w, out_h, out_bgra, out_error
    );
}

void request_win32_pdf_page_async(
    const std::string& sha256_key,
    const uint8_t* pdf_bytes,
    size_t pdf_len,
    uint32_t page_index,
    uint32_t target_width_px,
    void* notify_hwnd,
    uint32_t notify_msg
) {
    PdfMtaWorker::instance().request_async(
        sha256_key, pdf_bytes, pdf_len, page_index, target_width_px, false, PdfSourceCrop{}, notify_hwnd, notify_msg
    );
}

void request_win32_pdf_page_crop_async(
    const std::string& sha256_key,
    const uint8_t* pdf_bytes,
    size_t pdf_len,
    uint32_t page_index,
    uint32_t effective_page_width_px,
    const PdfSourceCrop& crop,
    void* notify_hwnd,
    uint32_t notify_msg
) {
    PdfMtaWorker::instance().request_async(
        sha256_key, pdf_bytes, pdf_len, page_index, effective_page_width_px, true, crop, notify_hwnd, notify_msg
    );
}

void drain_win32_pdf_async_results(std::vector<PdfAsyncPageResult>& out_results) {
    PdfMtaWorker::instance().drain_async_results(out_results);
}

void clear_win32_pdf_cache() {
    PdfMtaWorker::instance().clear_cache();
}

void shutdown_win32_pdf_worker() {
    PdfMtaWorker::instance().shutdown();
}

PdfRenderBatchResult render_win32_pdf_file(const std::string& path_utf8, uint32_t target_width_px) {
    PdfRenderBatchResult out{};
    std::vector<uint8_t> raw_bytes;
    if (!read_file_bytes_win32(path_utf8, raw_bytes, out.error)) {
        return out;
    }

    std::thread worker([&]() {
        // RAII guard declared FIRST so all WinRT objects release BEFORE uninit_apartment()!
        WinRtMtaGuard mta_guard;
        if (!mta_guard.initialized) {
            out.error = "Windows WinRT MTA initialization failed";
            return;
        }
        try {
            using namespace winrt::Windows::Storage::Streams;
            using namespace winrt::Windows::Data::Pdf;

            PdfDocument doc = load_pdf_doc_from_bytes(raw_bytes.data(), raw_bytes.size());
            const uint32_t total = std::min<uint32_t>(doc.PageCount(), 200u);
            out.pages.reserve(total);

            for (uint32_t i = 0; i < total; ++i) {
                PdfPage page = doc.GetPage(i);
                // WinRT PdfPage.Size() is in 96-DPI DIPs; convert to exact 72-DPI PDF points (* 0.75).
                const auto sz = page.Size();
                const double w_pt = sz.Width > 1.0 ? static_cast<double>(sz.Width) * 0.75 : 595.28;
                const double h_pt = sz.Height > 1.0 ? static_cast<double>(sz.Height) * 0.75 : 841.89;

                PdfPageRenderOptions opts{};
                const uint32_t dest_w = std::clamp<uint32_t>(target_width_px, 820u, 2200u);
                const uint32_t dest_h = std::clamp<uint32_t>(
                    static_cast<uint32_t>(std::round(static_cast<double>(dest_w) * (h_pt / w_pt))),
                    400u,
                    3600u
                );
                opts.DestinationWidth(dest_w);
                opts.DestinationHeight(dest_h);
                opts.BitmapEncoderId(winrt::Windows::Graphics::Imaging::BitmapEncoder::PngEncoderId());

                InMemoryRandomAccessStream stream{};
                page.RenderToStreamAsync(stream, opts).get();

                const uint64_t byte_len = stream.Size();
                if (byte_len >= 24 && byte_len < 32ULL * 1024ULL * 1024ULL) {
                    DataReader reader(stream.GetInputStreamAt(0));
                    reader.LoadAsync(static_cast<uint32_t>(byte_len)).get();
                    RenderedPdfPage rp{};
                    rp.width_pt = w_pt;
                    rp.height_pt = h_pt;
                    rp.png_bytes.resize(static_cast<size_t>(byte_len));
                    reader.ReadBytes(winrt::array_view<uint8_t>(rp.png_bytes));
                    out.pages.push_back(std::move(rp));
                }
                stream.Close();
                page.Close();
            }
        } catch (const winrt::hresult_error& ex) {
            out.pages.clear();
            out.error = format_winrt_hresult(ex);
        } catch (const std::exception& ex) {
            out.pages.clear();
            out.error = ex.what();
        } catch (...) {
            out.pages.clear();
            out.error = "Unknown error rendering companion PDF";
        }
    });
    worker.join();
    return out;
}

} // namespace swiftnote
