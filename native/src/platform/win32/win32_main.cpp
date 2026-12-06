#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <windows.h>
#include <windowsx.h>
#include <dwmapi.h>
#include <imm.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <tchar.h>
#include <tpcshrd.h>
#include <wincodec.h>
#include <wrl/client.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

#include "d2d_renderer.hpp"
#include "win32_audio.hpp"
#include "win32_diag.hpp"
#include "win32_pdf.hpp"
#include "win32_print.hpp"
#include "win32_updater.hpp"
#include "swiftnote/app.hpp"

namespace {

using namespace swiftnote;

constexpr wchar_t kWindowClassName[] = L"SwiftNoteSWindowClass";
constexpr UINT    kWmAppPdfPageReady = WM_APP + 101;
constexpr UINT    kWmAppUpdateState = WM_APP + 102;

#ifndef DWMWA_USE_IMMERSIVE_DARK_MODE
#define DWMWA_USE_IMMERSIVE_DARK_MODE 20
#endif

inline uint64_t steady_now_ms() noexcept {
    using namespace std::chrono;
    return static_cast<uint64_t>(duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count());
}

inline std::string wide_to_utf8(const std::wstring& w) {
    if (w.empty()) return {};
    int needed = WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr);
    if (needed <= 0) return {};
    std::string out(static_cast<size_t>(needed), '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), out.data(), needed, nullptr, nullptr);
    return out;
}

inline std::wstring utf8_to_wide(const std::string& s) {
    if (s.empty()) return {};
    int needed = MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
    if (needed <= 0) return {};
    std::wstring out(static_cast<size_t>(needed), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), out.data(), needed);
    return out;
}

struct ClipboardGuard {
    bool open = false;
    explicit ClipboardGuard(HWND hwnd) : open(OpenClipboard(hwnd) != 0) {}
    ~ClipboardGuard() {
        if (open) CloseClipboard();
    }
    ClipboardGuard(const ClipboardGuard&) = delete;
    ClipboardGuard& operator=(const ClipboardGuard&) = delete;
};

// Reads lossless PNG from clipboard if available, falling back cleanly to CF_DIBV5 / CF_DIB
// (handling 32-bit BGRA, 24-bit BGR, bottom-up & top-down rows; Rust core repairs 32-bit alpha==0!).
ClipboardImageData read_win32_clipboard_image(HWND hwnd) {
    ClipboardImageData out{};
    ClipboardGuard guard(hwnd);
    if (!guard.open) return out;

    // 1. Prefer native lossless PNG clipboard format (Snipping Tool, browsers, Figma, etc.)
    const UINT cf_png = RegisterClipboardFormatW(L"PNG");
    if (cf_png != 0 && IsClipboardFormatAvailable(cf_png)) {
        if (HANDLE h = GetClipboardData(cf_png)) {
            const SIZE_T sz = GlobalSize(h);
            if (sz > 8 && sz < 64u * 1024u * 1024u) {
                if (const auto* ptr = static_cast<const uint8_t*>(GlobalLock(h))) {
                    out.is_png = true;
                    out.bytes.assign(ptr, ptr + sz);
                    GlobalUnlock(h);
                    return out;
                }
            }
        }
    }

    // 2. Fallback: CF_DIBV5 or CF_DIB (Windows PrintScreen, Office, Explorer, legacy apps)
    UINT dib_fmt = 0;
    if (IsClipboardFormatAvailable(CF_DIBV5)) dib_fmt = CF_DIBV5;
    else if (IsClipboardFormatAvailable(CF_DIB)) dib_fmt = CF_DIB;
    if (dib_fmt == 0) return out;

    HANDLE h = GetClipboardData(dib_fmt);
    if (!h) return out;
    const SIZE_T total_sz = GlobalSize(h);
    if (total_sz < sizeof(BITMAPINFOHEADER)) return out;

    const auto* raw = static_cast<const uint8_t*>(GlobalLock(h));
    if (!raw) return out;

    BITMAPINFOHEADER bih{};
    std::memcpy(&bih, raw, sizeof(bih));
    const int32_t w = bih.biWidth;
    const bool top_down = (bih.biHeight < 0);
    const int32_t h_px = top_down ? -bih.biHeight : bih.biHeight;
    const uint16_t bpp = bih.biBitCount;

    if (w <= 0 || h_px <= 0 || w > 8192 || h_px > 8192 || (bpp != 24 && bpp != 32)) {
        GlobalUnlock(h);
        return out;
    }

    size_t pixel_offset = bih.biSize;
    if (bih.biSize == sizeof(BITMAPINFOHEADER) && bih.biCompression == BI_BITFIELDS) {
        pixel_offset += 12; // 3 DWORD channel masks immediately follow BITMAPINFOHEADER
    } else if (bih.biClrUsed > 0) {
        pixel_offset += static_cast<size_t>(bih.biClrUsed) * 4u;
    }

    const size_t src_stride = ((static_cast<size_t>(w) * static_cast<size_t>(bpp) + 31u) / 32u) * 4u;
    const size_t needed_bytes = pixel_offset + src_stride * static_cast<size_t>(h_px);
    if (needed_bytes > total_sz) {
        GlobalUnlock(h);
        return out;
    }

    out.is_png = false;
    out.width = static_cast<uint32_t>(w);
    out.height = static_cast<uint32_t>(h_px);
    out.bytes.resize(static_cast<size_t>(w) * static_cast<size_t>(h_px) * 4u);

    const uint8_t* src_base = raw + pixel_offset;
    for (int32_t y = 0; y < h_px; ++y) {
        const int32_t src_y = top_down ? y : (h_px - 1 - y);
        const uint8_t* srow = src_base + static_cast<size_t>(src_y) * src_stride;
        uint8_t* drow = out.bytes.data() + static_cast<size_t>(y) * static_cast<size_t>(w) * 4u;
        if (bpp == 32) {
            for (int32_t x = 0; x < w; ++x) {
                const uint8_t* sp = srow + static_cast<size_t>(x) * 4u;
                uint8_t* dp = drow + static_cast<size_t>(x) * 4u;
                dp[0] = sp[2]; // R
                dp[1] = sp[1]; // G
                dp[2] = sp[0]; // B
                dp[3] = sp[3]; // A (repaired by Rust normalize_clipboard_rgba if all-zero)
            }
        } else {
            for (int32_t x = 0; x < w; ++x) {
                const uint8_t* sp = srow + static_cast<size_t>(x) * 3u;
                uint8_t* dp = drow + static_cast<size_t>(x) * 4u;
                dp[0] = sp[2];
                dp[1] = sp[1];
                dp[2] = sp[0];
                dp[3] = 255;
            }
        }
    }

    GlobalUnlock(h);
    return out;
}

std::string read_win32_clipboard_text(HWND hwnd) {
    ClipboardGuard guard(hwnd);
    if (!guard.open || !IsClipboardFormatAvailable(CF_UNICODETEXT)) return {};
    HANDLE h = GetClipboardData(CF_UNICODETEXT);
    if (!h) return {};
    const auto* wptr = static_cast<const wchar_t*>(GlobalLock(h));
    if (!wptr) return {};
    std::wstring ws(wptr);
    GlobalUnlock(h);
    return wide_to_utf8(ws);
}

void write_win32_clipboard_text(HWND hwnd, const std::string& utf8) {
    ClipboardGuard guard(hwnd);
    if (!guard.open) return;
    EmptyClipboard();
    const std::wstring ws = utf8_to_wide(utf8);
    const size_t bytes = (ws.size() + 1) * sizeof(wchar_t);
    HGLOBAL mem = GlobalAlloc(GMEM_MOVEABLE, bytes);
    if (!mem) return;
    if (auto* dst = static_cast<wchar_t*>(GlobalLock(mem))) {
        std::memcpy(dst, ws.c_str(), bytes);
        GlobalUnlock(mem);
        SetClipboardData(CF_UNICODETEXT, mem);
    } else {
        GlobalFree(mem);
    }
}

void set_win32_ime_caret(HWND hwnd, float dpi, float dip_x, float dip_y, float dip_h) {
    HIMC himc = ImmGetContext(hwnd);
    if (!himc) return;
    const float scale = dpi / 96.0f;
    COMPOSITIONFORM cf{};
    cf.dwStyle = CFS_POINT;
    cf.ptCurrentPos.x = static_cast<LONG>(std::round(dip_x * scale));
    cf.ptCurrentPos.y = static_cast<LONG>(std::round((dip_y + dip_h) * scale));
    ImmSetCompositionWindow(himc, &cf);
    CANDIDATEFORM cand{};
    cand.dwIndex = 0;
    cand.dwStyle = CFS_CANDIDATEPOS;
    cand.ptCurrentPos = cf.ptCurrentPos;
    ImmSetCandidateWindow(himc, &cand);
    ImmReleaseContext(hwnd, himc);
}

std::wstring to_win32_long_path_main(const std::wstring& raw_path) {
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

bool win32_file_exists_utf8(const std::string& path_utf8) {
    if (path_utf8.empty()) return false;
    const std::wstring wp = to_win32_long_path_main(utf8_to_wide(path_utf8));
    if (wp.empty()) return false;
    const DWORD attrs = GetFileAttributesW(wp.c_str());
    return attrs != INVALID_FILE_ATTRIBUTES && (attrs & FILE_ATTRIBUTE_DIRECTORY) == 0;
}

bool win32_remove_file_utf8(const std::string& path_utf8) {
    if (path_utf8.empty()) return false;
    const std::wstring wp = to_win32_long_path_main(utf8_to_wide(path_utf8));
    if (wp.empty()) return false;
    return DeleteFileW(wp.c_str()) != 0;
}

std::string get_win32_known_folder_subpath(REFKNOWNFOLDERID folder_id, const wchar_t* env_fallback, const wchar_t* suffix) {
    PWSTR known = nullptr;
    if (SUCCEEDED(SHGetKnownFolderPath(folder_id, KF_FLAG_DEFAULT, nullptr, &known)) && known) {
        std::wstring p(known);
        CoTaskMemFree(known);
        p += suffix;
        return wide_to_utf8(p);
    }
    const DWORD needed = GetEnvironmentVariableW(env_fallback, nullptr, 0);
    if (needed > 0) {
        std::wstring p(static_cast<size_t>(needed), L'\0');
        const DWORD n = GetEnvironmentVariableW(env_fallback, p.data(), needed);
        if (n > 0 && n < needed) {
            p.resize(n);
            p += suffix;
            return wide_to_utf8(p);
        }
    }
    return {};
}

std::string get_win32_settings_path() {
    std::string p = get_win32_known_folder_subpath(FOLDERID_RoamingAppData, L"APPDATA", L"\\SwiftNoteS\\settings.json");
    return p.empty() ? "settings.json" : p;
}

std::string get_win32_draft_path(bool isolated_window) {
    if (isolated_window) {
        wchar_t suffix[96]{};
        std::swprintf(
            suffix,
            std::size(suffix),
            L"\\SwiftNoteS\\drafts\\autosave_%lu.swnote",
            static_cast<unsigned long>(GetCurrentProcessId())
        );
        std::string p = get_win32_known_folder_subpath(FOLDERID_LocalAppData, L"LOCALAPPDATA", suffix);
        return p.empty() ? "autosave_win.swnote" : p;
    }
    std::string p = get_win32_known_folder_subpath(FOLDERID_LocalAppData, L"LOCALAPPDATA", L"\\SwiftNoteS\\drafts\\autosave.swnote");
    return p.empty() ? "autosave.swnote" : p;
}

bool spawn_win32_new_window(const std::string& file_path_utf8) {
    wchar_t exe_path[MAX_PATH * 4]{};
    const DWORD n = GetModuleFileNameW(nullptr, exe_path, static_cast<DWORD>(std::size(exe_path)));
    if (n == 0 || n >= std::size(exe_path)) return false;

    std::wstring cmd = L"\"";
    cmd += exe_path;
    cmd += L"\" --new-window";
    if (!file_path_utf8.empty()) {
        cmd += L" \"";
        cmd += utf8_to_wide(file_path_utf8);
        cmd += L"\"";
    }
    std::vector<wchar_t> cmd_buf(cmd.begin(), cmd.end());
    cmd_buf.push_back(L'\0');

    STARTUPINFOW si{};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi{};
    if (!CreateProcessW(exe_path, cmd_buf.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi)) {
        return false;
    }
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return true;
}

bool query_windows_reduced_motion() {
    BOOL client_anim = TRUE;
    if (SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &client_anim, 0)) {
        return client_anim == FALSE;
    }
    return false;
}

bool query_windows_high_contrast() {
    HIGHCONTRASTW hc{};
    hc.cbSize = sizeof(hc);
    if (SystemParametersInfoW(SPI_GETHIGHCONTRAST, sizeof(hc), &hc, 0)) {
        return (hc.dwFlags & HCF_HIGHCONTRASTON) != 0;
    }
    return false;
}

void apply_titlebar_dark_mode(HWND hwnd, bool dark) {
    BOOL val = dark ? TRUE : FALSE;
    if (FAILED(DwmSetWindowAttribute(hwnd, DWMWA_USE_IMMERSIVE_DARK_MODE, &val, sizeof(val)))) {
        // Fallback attribute ID for older Windows 10 1903/1909 builds
        DwmSetWindowAttribute(hwnd, 19, &val, sizeof(val));
    }
}

bool ends_with_ci_ascii(const std::string& s, const char* ext) {
    const size_t elen = std::strlen(ext);
    if (s.size() < elen) return false;
    const size_t off = s.size() - elen;
    for (size_t i = 0; i < elen; ++i) {
        const char a = (s[off + i] >= 'A' && s[off + i] <= 'Z') ? static_cast<char>(s[off + i] + 32) : s[off + i];
        const char b = (ext[i] >= 'A' && ext[i] <= 'Z') ? static_cast<char>(ext[i] + 32) : ext[i];
        if (a != b) return false;
    }
    return true;
}

ClipboardImageData load_win32_image_file(const std::string& path_utf8) {
    ClipboardImageData out{};
    if (path_utf8.empty()) return out;
    const std::wstring wpath = utf8_to_wide(path_utf8);
    if (wpath.empty()) return out;

    // Fast path for PNG: read raw bytes directly with zero re-encoding.
    if (ends_with_ci_ascii(path_utf8, ".png")) {
        HANDLE h = CreateFileW(wpath.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (h == INVALID_HANDLE_VALUE) return out;
        LARGE_INTEGER sz{};
        if (GetFileSizeEx(h, &sz) && sz.QuadPart > 16 && sz.QuadPart <= 64LL * 1024LL * 1024LL) {
            out.bytes.resize(static_cast<size_t>(sz.QuadPart));
            DWORD read_bytes = 0;
            if (ReadFile(h, out.bytes.data(), static_cast<DWORD>(out.bytes.size()), &read_bytes, nullptr) &&
                read_bytes == out.bytes.size()) {
                out.is_png = true;
            } else {
                out.bytes.clear();
            }
        }
        CloseHandle(h);
        return out;
    }

    // Decode JPEG / BMP / GIF / WEBP via built-in Windows Imaging Component (WIC, 0 external DLLs).
    Microsoft::WRL::ComPtr<IWICImagingFactory> factory;
    if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&factory)))) {
        return out;
    }
    Microsoft::WRL::ComPtr<IWICBitmapDecoder> decoder;
    if (FAILED(factory->CreateDecoderFromFilename(wpath.c_str(), nullptr, GENERIC_READ, WICDecodeMetadataCacheOnLoad, &decoder))) {
        return out;
    }
    Microsoft::WRL::ComPtr<IWICBitmapFrameDecode> frame;
    if (FAILED(decoder->GetFrame(0, &frame))) return out;

    UINT w = 0;
    UINT h = 0;
    if (FAILED(frame->GetSize(&w, &h)) || w == 0 || h == 0 || w > 12000 || h > 12000) return out;

    Microsoft::WRL::ComPtr<IWICFormatConverter> converter;
    if (FAILED(factory->CreateFormatConverter(&converter))) return out;
    if (FAILED(converter->Initialize(
            frame.Get(), GUID_WICPixelFormat32bppRGBA, WICBitmapDitherTypeNone, nullptr, 0.0, WICBitmapPaletteTypeCustom))) {
        return out;
    }

    const uint64_t stride = static_cast<uint64_t>(w) * 4ULL;
    const uint64_t total = stride * static_cast<uint64_t>(h);
    if (total > 128ULL * 1024ULL * 1024ULL) return out;

    out.bytes.resize(static_cast<size_t>(total));
    if (FAILED(converter->CopyPixels(nullptr, static_cast<UINT>(stride), static_cast<UINT>(total), out.bytes.data()))) {
        out.bytes.clear();
        return out;
    }
    out.is_png = false;
    out.width = static_cast<uint32_t>(w);
    out.height = static_cast<uint32_t>(h);
    return out;
}

bool query_windows_system_dark_mode() {
    DWORD val = 1;
    DWORD sz = sizeof(val);
    if (RegGetValueW(
            HKEY_CURRENT_USER,
            L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
            L"AppsUseLightTheme",
            RRF_RT_REG_DWORD,
            nullptr,
            &val,
            &sz
        ) == ERROR_SUCCESS) {
        return val == 0;
    }
    return false;
}

struct Win32AppState {
    HWND                              hwnd = nullptr;
    std::unique_ptr<D2D1Renderer>     renderer;
    std::unique_ptr<Win32AudioEngine> audio_engine;
    std::unique_ptr<Win32Updater>     updater;
    std::unique_ptr<SwiftNoteApp>     app;
    float                         dpi = 96.0f;
    bool                          dirty_frame = true;
    bool                          mouse_captured = false;
    bool                          fullscreen = false;
    uint16_t                      pending_high_surrogate = 0;
    float                         ime_dip_x = 120.0f;
    float                         ime_dip_y = 120.0f;
    float                         ime_dip_h = 20.0f;
    WINDOWPLACEMENT               saved_placement{sizeof(WINDOWPLACEMENT)};
    std::vector<PointerPacket>    pen_batch_scratch;

    void toggle_fullscreen() {
        const DWORD style = static_cast<DWORD>(GetWindowLongW(hwnd, GWL_STYLE));
        if (!fullscreen) {
            MONITORINFO mi{sizeof(MONITORINFO)};
            if (GetWindowPlacement(hwnd, &saved_placement) &&
                GetMonitorInfoW(MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST), &mi)) {
                SetWindowLongW(hwnd, GWL_STYLE, static_cast<LONG>(style & ~WS_OVERLAPPEDWINDOW));
                SetWindowPos(
                    hwnd, HWND_TOP,
                    mi.rcMonitor.left, mi.rcMonitor.top,
                    mi.rcMonitor.right - mi.rcMonitor.left,
                    mi.rcMonitor.bottom - mi.rcMonitor.top,
                    SWP_NOOWNERZORDER | SWP_FRAMECHANGED
                );
                fullscreen = true;
            }
        } else {
            SetWindowLongW(hwnd, GWL_STYLE, static_cast<LONG>(style | WS_OVERLAPPEDWINDOW));
            SetWindowPlacement(hwnd, &saved_placement);
            SetWindowPos(
                hwnd, nullptr, 0, 0, 0, 0,
                SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOOWNERZORDER | SWP_FRAMECHANGED
            );
            fullscreen = false;
        }
        dirty_frame = true;
    }

    struct PointerDeviceRectCacheEntry {
        HANDLE device = nullptr;
        RECT   dev_rect{};
        RECT   disp_rect{};
    };
    PointerDeviceRectCacheEntry   ptr_dev_cache[4]{};
    size_t                        ptr_dev_cache_count = 0;

    void invalidate_pointer_device_cache() noexcept {
        ptr_dev_cache_count = 0;
    }

    bool lookup_pointer_device_rects(HANDLE dev, RECT& out_dev, RECT& out_disp) {
        if (!dev) return false;
        for (size_t i = 0; i < ptr_dev_cache_count; ++i) {
            if (ptr_dev_cache[i].device == dev) {
                out_dev = ptr_dev_cache[i].dev_rect;
                out_disp = ptr_dev_cache[i].disp_rect;
                return true;
            }
        }
        RECT dr{}, dispr{};
        if (!GetPointerDeviceRects(dev, &dr, &dispr) || dr.right <= dr.left || dr.bottom <= dr.top) {
            return false;
        }
        const size_t slot = (ptr_dev_cache_count < 4) ? ptr_dev_cache_count++ : 3;
        ptr_dev_cache[slot] = {dev, dr, dispr};
        out_dev = dr;
        out_disp = dispr;
        return true;
    }

    // Converts a raw POINTER_INFO himetric position to sub-pixel DIPs using cached device rects
    // and pre-queried client origin (zero per-sample Win32 syscalls inside 240Hz+ history bursts!).
    void pointer_to_dips_with_origin(const POINTER_INFO& pi, POINT client_origin, float& out_x, float& out_y) {
        RECT dev_rect{};
        RECT disp_rect{};
        if (lookup_pointer_device_rects(pi.sourceDevice, dev_rect, disp_rect)) {
            const double norm_x = static_cast<double>(pi.ptHimetricLocationRaw.x - dev_rect.left) /
                                  static_cast<double>(dev_rect.right - dev_rect.left);
            const double norm_y = static_cast<double>(pi.ptHimetricLocationRaw.y - dev_rect.top) /
                                  static_cast<double>(dev_rect.bottom - dev_rect.top);
            const double screen_px_x = static_cast<double>(disp_rect.left) + norm_x * static_cast<double>(disp_rect.right - disp_rect.left);
            const double screen_px_y = static_cast<double>(disp_rect.top) + norm_y * static_cast<double>(disp_rect.bottom - disp_rect.top);

            const double scale = 96.0 / static_cast<double>(dpi);
            out_x = static_cast<float>((screen_px_x - static_cast<double>(client_origin.x)) * scale);
            out_y = static_cast<float>((screen_px_y - static_cast<double>(client_origin.y)) * scale);
            return;
        }
        POINT pt = pi.ptPixelLocation;
        ScreenToClient(hwnd, &pt);
        const float scale = 96.0f / dpi;
        out_x = static_cast<float>(pt.x) * scale;
        out_y = static_cast<float>(pt.y) * scale;
    }

    void pointer_to_dips(const POINTER_INFO& pi, float& out_x, float& out_y) {
        POINT origin{0, 0};
        ClientToScreen(hwnd, &origin);
        pointer_to_dips_with_origin(pi, origin, out_x, out_y);
    }

    PointerPacket build_pen_packet_with_origin(const POINTER_PEN_INFO& ppi, POINT client_origin) {
        PointerPacket pkt{};
        pointer_to_dips_with_origin(ppi.pointerInfo, client_origin, pkt.screen_x, pkt.screen_y);
        pkt.pressure = (ppi.penMask & PEN_MASK_PRESSURE)
            ? std::clamp(static_cast<float>(ppi.pressure) / 1024.0f, 0.0f, 1.0f)
            : 0.5f;
        pkt.tilt_x = (ppi.penMask & PEN_MASK_TILT_X)
            ? std::clamp(static_cast<float>(ppi.tiltX) / 90.0f, -1.0f, 1.0f)
            : 0.0f;
        pkt.tilt_y = (ppi.penMask & PEN_MASK_TILT_Y)
            ? std::clamp(static_cast<float>(ppi.tiltY) / 90.0f, -1.0f, 1.0f)
            : 0.0f;
        pkt.timestamp_ms = ppi.pointerInfo.dwTime ? static_cast<uint64_t>(ppi.pointerInfo.dwTime) : steady_now_ms();
        pkt.pointer_id = ppi.pointerInfo.pointerId;
        pkt.device = PointerDevice::Pen;
        pkt.eraser_tip = (ppi.penFlags & (PEN_FLAG_ERASER | PEN_FLAG_INVERTED)) != 0;
        pkt.barrel_pressed = (ppi.penFlags & PEN_FLAG_BARREL) != 0;
        pkt.left_button = true;
        return pkt;
    }

    PointerPacket build_pen_packet(const POINTER_PEN_INFO& ppi) {
        POINT origin{0, 0};
        ClientToScreen(hwnd, &origin);
        return build_pen_packet_with_origin(ppi, origin);
    }
};

std::string show_save_dialog(HWND hwnd, const std::string& default_name, SaveFileKind kind) {
    using Microsoft::WRL::ComPtr;
    ComPtr<IFileSaveDialog> dlg;
    if (FAILED(CoCreateInstance(CLSID_FileSaveDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dlg)))) {
        return {};
    }

    COMDLG_FILTERSPEC filters[2]{};
    const wchar_t* def_ext = L"swnote";
    if (kind == SaveFileKind::Swnote) {
        filters[0] = {L"Swift note Document (*.swnote)", L"*.swnote"};
        def_ext = L"swnote";
    } else if (kind == SaveFileKind::Pdf) {
        filters[0] = {L"PDF Document (*.pdf)", L"*.pdf"};
        def_ext = L"pdf";
    } else if (kind == SaveFileKind::Xopp) {
        filters[0] = {L"Xournal++ / Swift note (*.xopp)", L"*.xopp"};
        def_ext = L"xopp";
    } else {
        filters[0] = {L"Swift note Editable PNG (*.png)", L"*.png"};
        def_ext = L"png";
    }
    filters[1] = {L"All Files (*.*)", L"*.*"};

    dlg->SetFileTypes(2, filters);
    dlg->SetFileTypeIndex(1);
    dlg->SetDefaultExtension(def_ext);

    const std::wstring wdef = utf8_to_wide(default_name);
    if (!wdef.empty()) {
        dlg->SetFileName(wdef.c_str());
    }

    DWORD opts = 0;
    if (SUCCEEDED(dlg->GetOptions(&opts))) {
        dlg->SetOptions(opts | FOS_OVERWRITEPROMPT | FOS_PATHMUSTEXIST | FOS_NOCHANGEDIR);
    }
    if (SUCCEEDED(dlg->Show(hwnd))) {
        ComPtr<IShellItem> item;
        if (SUCCEEDED(dlg->GetResult(&item))) {
            PWSTR wpath = nullptr;
            if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &wpath)) && wpath) {
                std::string out = wide_to_utf8(wpath);
                CoTaskMemFree(wpath);
                return out;
            }
        }
    }
    return {};
}

std::string show_open_dialog(HWND hwnd) {
    using Microsoft::WRL::ComPtr;
    ComPtr<IFileOpenDialog> dlg;
    if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dlg)))) {
        return {};
    }

    static constexpr COMDLG_FILTERSPEC kFilters[] = {
        {L"All Supported Notes (*.swnote;*.pdf;*.xopp;*.png)", L"*.swnote;*.pdf;*.xopp;*.png"},
        {L"Swift note Documents (*.swnote)", L"*.swnote"},
        {L"PDF Documents (*.pdf)", L"*.pdf"},
        {L"Xournal++ Notes (*.xopp)", L"*.xopp"},
        {L"Swift note Editable PNG (*.png)", L"*.png"},
        {L"All Files (*.*)", L"*.*"},
    };
    dlg->SetFileTypes(static_cast<UINT>(std::size(kFilters)), kFilters);
    dlg->SetFileTypeIndex(1);

    DWORD opts = 0;
    if (SUCCEEDED(dlg->GetOptions(&opts))) {
        dlg->SetOptions(opts | FOS_FILEMUSTEXIST | FOS_PATHMUSTEXIST | FOS_NOCHANGEDIR);
    }
    if (SUCCEEDED(dlg->Show(hwnd))) {
        ComPtr<IShellItem> item;
        if (SUCCEEDED(dlg->GetResult(&item))) {
            PWSTR wpath = nullptr;
            if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &wpath)) && wpath) {
                std::string out = wide_to_utf8(wpath);
                CoTaskMemFree(wpath);
                return out;
            }
        }
    }
    return {};
}

std::string show_open_image_dialog(HWND hwnd) {
    using Microsoft::WRL::ComPtr;
    ComPtr<IFileOpenDialog> dlg;
    if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dlg)))) {
        return {};
    }

    static constexpr COMDLG_FILTERSPEC kFilters[] = {
        {L"Image Files (*.png;*.jpg;*.jpeg;*.bmp;*.gif;*.webp)", L"*.png;*.jpg;*.jpeg;*.bmp;*.gif;*.webp"},
        {L"PNG Images (*.png)", L"*.png"},
        {L"JPEG Images (*.jpg;*.jpeg)", L"*.jpg;*.jpeg"},
        {L"All Files (*.*)", L"*.*"},
    };
    dlg->SetFileTypes(static_cast<UINT>(std::size(kFilters)), kFilters);
    dlg->SetFileTypeIndex(1);

    DWORD opts = 0;
    if (SUCCEEDED(dlg->GetOptions(&opts))) {
        dlg->SetOptions(opts | FOS_FILEMUSTEXIST | FOS_PATHMUSTEXIST | FOS_NOCHANGEDIR);
    }
    if (SUCCEEDED(dlg->Show(hwnd))) {
        ComPtr<IShellItem> item;
        if (SUCCEEDED(dlg->GetResult(&item))) {
            PWSTR wpath = nullptr;
            if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &wpath)) && wpath) {
                std::string out = wide_to_utf8(wpath);
                CoTaskMemFree(wpath);
                return out;
            }
        }
    }
    return {};
}

std::string show_pick_folder_dialog(HWND hwnd) {
    using Microsoft::WRL::ComPtr;
    ComPtr<IFileOpenDialog> dlg;
    if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dlg)))) {
        return {};
    }
    DWORD opts = 0;
    if (SUCCEEDED(dlg->GetOptions(&opts))) {
        dlg->SetOptions(opts | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM | FOS_PATHMUSTEXIST | FOS_NOCHANGEDIR);
    }
    if (SUCCEEDED(dlg->Show(hwnd))) {
        ComPtr<IShellItem> item;
        if (SUCCEEDED(dlg->GetResult(&item))) {
            PWSTR wpath = nullptr;
            if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &wpath)) && wpath) {
                std::string out = wide_to_utf8(wpath);
                CoTaskMemFree(wpath);
                return out;
            }
        }
    }
    return {};
}

LRESULT CALLBACK wnd_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    auto* st = reinterpret_cast<Win32AppState*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));

    switch (msg) {
    case WM_NCCREATE: {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lp);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(cs->lpCreateParams));
        return TRUE;
    }
    case WM_SIZE: {
        if (st && st->app && wp == SIZE_MINIMIZED) {
            st->app->on_window_minimized();
            return 0;
        }
        if (st && st->renderer && st->app && wp != SIZE_MINIMIZED) {
            const uint32_t w = LOWORD(lp);
            const uint32_t h = HIWORD(lp);
            if (w > 0 && h > 0) {
                st->renderer->resize(w, h, st->dpi);
                st->app->on_resize(st->renderer->dip_width(), st->renderer->dip_height());
                st->dirty_frame = true;
            }
        }
        return 0;
    }
    case WM_DPICHANGED: {
        if (st && st->renderer && st->app) {
            st->invalidate_pointer_device_cache();
            st->dpi = static_cast<float>(HIWORD(wp));
            const auto* rc = reinterpret_cast<const RECT*>(lp);
            SetWindowPos(
                hwnd, nullptr,
                rc->left, rc->top,
                rc->right - rc->left, rc->bottom - rc->top,
                SWP_NOZORDER | SWP_NOACTIVATE
            );
            RECT cr{};
            GetClientRect(hwnd, &cr);
            st->renderer->resize(
                static_cast<uint32_t>(std::max<LONG>(1, cr.right - cr.left)),
                static_cast<uint32_t>(std::max<LONG>(1, cr.bottom - cr.top)),
                st->dpi
            );
            st->app->on_resize(st->renderer->dip_width(), st->renderer->dip_height());
            st->dirty_frame = true;
        }
        return 0;
    }
    case WM_DISPLAYCHANGE: {
        if (st) st->invalidate_pointer_device_cache();
        return 0;
    }
    case kWmAppPdfPageReady: {
        if (st) st->dirty_frame = true;
        return 0;
    }
    case kWmAppUpdateState: {
        if (st) st->dirty_frame = true;
        return 0;
    }
    case WM_CONTEXTMENU:
        return 0;
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps{};
        BeginPaint(hwnd, &ps);
        if (st && st->app) {
            st->app->render_frame();
            st->dirty_frame = false;
        }
        EndPaint(hwnd, &ps);
        return 0;
    }

    // ---- Native WM_POINTER 240Hz+ Hardware Stylus & Multi-Touch ----
    case WM_POINTERENTER: {
        if (st && st->app) {
            POINTER_INPUT_TYPE ptype = PT_POINTER;
            if (GetPointerType(GET_POINTERID_WPARAM(wp), &ptype) && ptype == PT_PEN) {
                st->app->on_pen_proximity(true);
            }
        }
        return 0;
    }
    case WM_POINTERLEAVE: {
        if (st && st->app) {
            POINTER_INPUT_TYPE ptype = PT_POINTER;
            if (GetPointerType(GET_POINTERID_WPARAM(wp), &ptype) && ptype == PT_PEN) {
                st->app->on_pen_proximity(false);
            }
        }
        return 0;
    }
    case WM_POINTERDOWN: {
        if (!st || !st->app) break;
        const UINT32 pid = GET_POINTERID_WPARAM(wp);
        POINTER_INPUT_TYPE ptype = PT_POINTER;
        if (!GetPointerType(pid, &ptype)) break;
        if (ptype == PT_PEN) {
            POINTER_PEN_INFO ppi{};
            if (GetPointerPenInfo(pid, &ppi)) {
                st->app->on_pen_proximity(true);
                st->app->on_pointer_down(st->build_pen_packet(ppi));
                return 0;
            }
        } else if (ptype == PT_TOUCH) {
            POINTER_INFO pi{};
            if (GetPointerInfo(pid, &pi)) {
                PointerPacket pkt{};
                st->pointer_to_dips(pi, pkt.screen_x, pkt.screen_y);
                pkt.pointer_id = pid;
                pkt.device = PointerDevice::Touch;
                pkt.pressure = 0.5f;
                pkt.timestamp_ms = pi.dwTime ? static_cast<uint64_t>(pi.dwTime) : steady_now_ms();
                st->app->on_pointer_down(pkt);
                return 0;
            }
        }
        break;
    }
    case WM_POINTERUPDATE: {
        if (!st || !st->app) break;
        const UINT32 pid = GET_POINTERID_WPARAM(wp);
        POINTER_INPUT_TYPE ptype = PT_POINTER;
        if (!GetPointerType(pid, &ptype)) break;
        if (ptype == PT_PEN) {
            POINTER_PEN_INFO ppi{};
            if (GetPointerPenInfo(pid, &ppi)) {
                if ((ppi.pointerInfo.pointerFlags & POINTER_FLAG_INCONTACT) == 0) {
                    float sx = 0.0f, sy = 0.0f;
                    st->pointer_to_dips(ppi.pointerInfo, sx, sy);
                    st->app->on_hover_move(sx, sy);
                    return 0;
                }
                UINT32 hist_count = std::min<UINT32>(64u, std::max<UINT32>(1u, ppi.pointerInfo.historyCount));
                POINTER_PEN_INFO hist[64]{};
                POINT origin{0, 0};
                ClientToScreen(hwnd, &origin);
                if (hist_count > 1 && GetPointerPenInfoHistory(pid, &hist_count, hist)) {
                    st->pen_batch_scratch.clear();
                    for (int i = static_cast<int>(hist_count) - 1; i >= 0; --i) {
                        st->pen_batch_scratch.push_back(st->build_pen_packet_with_origin(hist[static_cast<size_t>(i)], origin));
                    }
                    st->app->on_pointer_move_batch(st->pen_batch_scratch.data(), st->pen_batch_scratch.size());
                } else {
                    PointerPacket pkt = st->build_pen_packet_with_origin(ppi, origin);
                    st->app->on_pointer_move_batch(&pkt, 1);
                }
                return 0;
            }
        } else if (ptype == PT_TOUCH) {
            POINTER_INFO pi{};
            if (GetPointerInfo(pid, &pi)) {
                PointerPacket pkt{};
                st->pointer_to_dips(pi, pkt.screen_x, pkt.screen_y);
                pkt.pointer_id = pid;
                pkt.device = PointerDevice::Touch;
                pkt.pressure = 0.5f;
                pkt.timestamp_ms = pi.dwTime ? static_cast<uint64_t>(pi.dwTime) : steady_now_ms();
                st->app->on_pointer_move_batch(&pkt, 1);
                return 0;
            }
        }
        break;
    }
    case WM_POINTERUP: {
        if (!st || !st->app) break;
        const UINT32 pid = GET_POINTERID_WPARAM(wp);
        POINTER_INPUT_TYPE ptype = PT_POINTER;
        if (!GetPointerType(pid, &ptype)) break;
        if (ptype == PT_PEN) {
            POINTER_PEN_INFO ppi{};
            if (GetPointerPenInfo(pid, &ppi)) {
                st->app->on_pointer_up(st->build_pen_packet(ppi));
                return 0;
            }
        } else if (ptype == PT_TOUCH) {
            POINTER_INFO pi{};
            if (GetPointerInfo(pid, &pi)) {
                PointerPacket pkt{};
                st->pointer_to_dips(pi, pkt.screen_x, pkt.screen_y);
                pkt.pointer_id = pid;
                pkt.device = PointerDevice::Touch;
                pkt.timestamp_ms = pi.dwTime ? static_cast<uint64_t>(pi.dwTime) : steady_now_ms();
                st->app->on_pointer_up(pkt);
                return 0;
            }
        }
        break;
    }
    case WM_POINTERCAPTURECHANGED: {
        if (st && st->app) {
            st->app->on_pointer_cancel(GET_POINTERID_WPARAM(wp));
        }
        return 0;
    }

    // ---- Precision Mouse Input (ignores synthetic pen/touch mouse messages!) ----
    case WM_LBUTTONDOWN:
    case WM_RBUTTONDOWN:
    case WM_MBUTTONDOWN: {
        if ((GetMessageExtraInfo() & 0xFFFFFF00) == 0xFF515700) return 0;
        if (!st || !st->app) break;
        SetCapture(hwnd);
        st->mouse_captured = true;
        const float scale = 96.0f / st->dpi;
        PointerPacket pkt{};
        pkt.screen_x = static_cast<float>(GET_X_LPARAM(lp)) * scale;
        pkt.screen_y = static_cast<float>(GET_Y_LPARAM(lp)) * scale;
        pkt.pressure = 0.55f;
        pkt.timestamp_ms = steady_now_ms();
        pkt.pointer_id = 1;
        pkt.device = PointerDevice::Mouse;
        pkt.left_button = (msg == WM_LBUTTONDOWN);
        pkt.right_button = (msg == WM_RBUTTONDOWN);
        pkt.middle_button = (msg == WM_MBUTTONDOWN);
        st->app->on_pointer_down(pkt);
        return 0;
    }
    case WM_MOUSEMOVE: {
        if ((GetMessageExtraInfo() & 0xFFFFFF00) == 0xFF515700) return 0;
        if (!st || !st->app) break;
        const float scale = 96.0f / st->dpi;
        const float sx = static_cast<float>(GET_X_LPARAM(lp)) * scale;
        const float sy = static_cast<float>(GET_Y_LPARAM(lp)) * scale;
        if (st->mouse_captured || (wp & (MK_LBUTTON | MK_RBUTTON | MK_MBUTTON))) {
            PointerPacket pkt{};
            pkt.screen_x = sx;
            pkt.screen_y = sy;
            pkt.pressure = 0.55f;
            pkt.timestamp_ms = steady_now_ms();
            pkt.pointer_id = 1;
            pkt.device = PointerDevice::Mouse;
            pkt.left_button = (wp & MK_LBUTTON) != 0;
            pkt.right_button = (wp & MK_RBUTTON) != 0;
            pkt.middle_button = (wp & MK_MBUTTON) != 0;
            st->app->on_pointer_move_batch(&pkt, 1);
        } else {
            st->app->on_hover_move(sx, sy);
        }
        return 0;
    }
    case WM_LBUTTONUP:
    case WM_RBUTTONUP:
    case WM_MBUTTONUP: {
        if ((GetMessageExtraInfo() & 0xFFFFFF00) == 0xFF515700) return 0;
        if (!st || !st->app) break;
        if (st->mouse_captured) {
            ReleaseCapture();
            st->mouse_captured = false;
        }
        const float scale = 96.0f / st->dpi;
        PointerPacket pkt{};
        pkt.screen_x = static_cast<float>(GET_X_LPARAM(lp)) * scale;
        pkt.screen_y = static_cast<float>(GET_Y_LPARAM(lp)) * scale;
        pkt.timestamp_ms = steady_now_ms();
        pkt.pointer_id = 1;
        pkt.device = PointerDevice::Mouse;
        st->app->on_pointer_up(pkt);
        return 0;
    }
    case WM_MOUSEWHEEL: {
        if (!st || !st->app) break;
        POINT pt{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
        ScreenToClient(hwnd, &pt);
        const float scale = 96.0f / st->dpi;
        const float delta = static_cast<float>(GET_WHEEL_DELTA_WPARAM(wp)) / static_cast<float>(WHEEL_DELTA);
        const bool ctrl = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
        const bool shift = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
        st->app->on_mouse_wheel(static_cast<float>(pt.x) * scale, static_cast<float>(pt.y) * scale, delta, ctrl, shift);
        return 0;
    }
    case WM_LBUTTONDBLCLK: {
        if ((GetMessageExtraInfo() & 0xFFFFFF00) == 0xFF515700) return 0;
        if (!st || !st->app) break;
        const float scale = 96.0f / st->dpi;
        st->app->on_double_click(
            static_cast<float>(GET_X_LPARAM(lp)) * scale,
            static_cast<float>(GET_Y_LPARAM(lp)) * scale
        );
        return 0;
    }
    case WM_CHAR: {
        if (!st || !st->app) break;
        const uint16_t ch = static_cast<uint16_t>(wp);
        if (ch >= 0xD800u && ch <= 0xDBFFu) {
            st->pending_high_surrogate = ch;
            return 0;
        }
        uint32_t cp = ch;
        if (ch >= 0xDC00u && ch <= 0xDFFFu && st->pending_high_surrogate != 0) {
            cp = 0x10000u + ((static_cast<uint32_t>(st->pending_high_surrogate - 0xD800u) << 10)
                | static_cast<uint32_t>(ch - 0xDC00u));
            st->pending_high_surrogate = 0;
        } else {
            st->pending_high_surrogate = 0;
        }
        if (cp >= 32u || cp == '\r' || cp == '\n' || cp == '\t') {
            st->app->on_text_char(cp);
        }
        return 0;
    }
    case WM_IME_STARTCOMPOSITION: {
        if (st) {
            set_win32_ime_caret(hwnd, st->dpi, st->ime_dip_x, st->ime_dip_y, st->ime_dip_h);
        }
        break;
    }
    case WM_KEYDOWN: {
        if (!st || !st->app) break;
        const bool ctrl = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
        const bool shift = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
        const bool alt = (GetKeyState(VK_MENU) & 0x8000) != 0;
        st->app->on_key_down(static_cast<uint32_t>(wp), ctrl, shift, alt);
        return 0;
    }
    case WM_KEYUP: {
        if (st && st->app) {
            st->app->on_key_up(static_cast<uint32_t>(wp));
        }
        return 0;
    }
    case WM_ACTIVATEAPP: {
        if (wp == FALSE && st && st->app) {
            st->app->flush_autosave_now(false);
        }
        return 0;
    }
    case WM_DROPFILES: {
        HDROP hdrop = reinterpret_cast<HDROP>(wp);
        if (st && st->app && hdrop) {
            POINT pt{};
            DragQueryPoint(hdrop, &pt);
            const float scale = (st->dpi > 0.0f) ? (96.0f / st->dpi) : 1.0f;
            const float dip_x = static_cast<float>(pt.x) * scale;
            const float dip_y = static_cast<float>(pt.y) * scale;

            const UINT count = DragQueryFileW(hdrop, 0xFFFFFFFFu, nullptr, 0);
            std::vector<std::string> dropped;
            dropped.reserve(count);
            for (UINT i = 0; i < count; ++i) {
                const UINT len = DragQueryFileW(hdrop, i, nullptr, 0);
                if (len == 0) continue;
                std::wstring wbuf(static_cast<size_t>(len) + 1, L'\0');
                if (DragQueryFileW(hdrop, i, wbuf.data(), len + 1) > 0) {
                    wbuf.resize(len);
                    dropped.push_back(wide_to_utf8(wbuf));
                }
            }
            DragFinish(hdrop);
            if (!dropped.empty()) {
                st->app->on_files_dropped(dropped, dip_x, dip_y);
            }
        } else if (hdrop) {
            DragFinish(hdrop);
        }
        return 0;
    }
    case WM_CLOSE: {
        if (st && st->app && !st->app->on_window_close_requested()) {
            return 0;
        }
        DestroyWindow(hwnd);
        return 0;
    }
    case WM_KILLFOCUS: {
        if (st && st->app) {
            st->app->on_key_up(VK_SHIFT);
            st->app->on_key_up(VK_SPACE);
        }
        return 0;
    }
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    default:
        break;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

} // namespace

int WINAPI wWinMain(HINSTANCE hinst, HINSTANCE, PWSTR, int cmd_show) {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    init_win32_diagnostics();
    {
        const uint32_t rust_abi = sn_abi_version();
        char boot_msg[160]{};
        std::snprintf(
            boot_msg,
            sizeof(boot_msg),
            "Swift note S starting (abi_rust=%u, abi_header=%u)",
            rust_abi,
            static_cast<unsigned>(SN_ABI_VERSION)
        );
        log_win32_diag(
            rust_abi == SN_ABI_VERSION ? DiagLevel::Info : DiagLevel::Error,
            "BOOT",
            boot_msg
        );
    }

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.style = CS_HREDRAW | CS_VREDRAW | CS_DBLCLKS;
    wc.lpfnWndProc = wnd_proc;
    wc.hInstance = hinst;
    wc.hIcon = LoadIconW(hinst, MAKEINTRESOURCEW(101));
    wc.hIconSm = LoadIconW(hinst, MAKEINTRESOURCEW(101));
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.lpszClassName = kWindowClassName;
    if (!RegisterClassExW(&wc)) {
        CoUninitialize();
        return 1;
    }

    auto state = std::make_unique<Win32AppState>();
    state->pen_batch_scratch.reserve(64);

    HWND hwnd = CreateWindowExW(
        0,
        kWindowClassName,
        L"grid (1/1) - Swift note S",
        WS_OVERLAPPEDWINDOW,
        CW_USEDEFAULT,
        CW_USEDEFAULT,
        1366,
        820,
        nullptr,
        nullptr,
        hinst,
        state.get()
    );
    if (!hwnd) {
        CoUninitialize();
        return 1;
    }
    state->hwnd = hwnd;

    apply_titlebar_dark_mode(hwnd, false);

    // Disable Windows press-and-hold, flicks, and pen ripple delays so stylus starts inking in <1ms!
    DragAcceptFiles(hwnd, TRUE);
    EnableMouseInPointer(FALSE);
    {
        const DWORD_PTR tablet_flags =
            TABLET_DISABLE_PRESSANDHOLD |
            TABLET_DISABLE_PENTAPFEEDBACK |
            TABLET_DISABLE_PENBARRELFEEDBACK |
            TABLET_DISABLE_TOUCHUIFORCEON |
            TABLET_DISABLE_FLICKS |
            TABLET_DISABLE_SMOOTHSCROLLING |
            TABLET_DISABLE_FLICKFALLBACKKEYS;
        SetPropW(hwnd, MICROSOFT_TABLETPENSERVICE_PROPERTY, reinterpret_cast<HANDLE>(tablet_flags));
    }

    state->dpi = static_cast<float>(GetDpiForWindow(hwnd));
    RECT cr{};
    GetClientRect(hwnd, &cr);
    const uint32_t cw = static_cast<uint32_t>(std::max<LONG>(1, cr.right - cr.left));
    const uint32_t ch = static_cast<uint32_t>(std::max<LONG>(1, cr.bottom - cr.top));

    state->renderer = std::make_unique<D2D1Renderer>();
    if (!state->renderer->initialize(hwnd, cw, ch, state->dpi)) {
        MessageBoxW(hwnd, L"Failed to initialize Direct3D 11 / Direct2D 1.3 GPU engine.", L"Swift note S", MB_ICONERROR);
        DestroyWindow(hwnd);
        CoUninitialize();
        return 1;
    }

    PlatformHost host{};
    host.show_save_file_dialog = [hwnd](const std::string& def, SaveFileKind k) { return show_save_dialog(hwnd, def, k); };
    host.show_open_file_dialog = [hwnd]() { return show_open_dialog(hwnd); };
    host.show_open_image_dialog = [hwnd]() { return show_open_image_dialog(hwnd); };
    host.show_pick_folder_dialog = [hwnd]() { return show_pick_folder_dialog(hwnd); };
    host.probe_pdf_file = [](const std::string& path) { return probe_win32_pdf_file(path); };
    host.render_pdf_file = [](const std::string& path) { return render_win32_pdf_file(path, 1640); };
    host.rasterize_pdf_page_rgba = [](
        const std::string& sha256,
        const uint8_t* pdf_bytes,
        size_t pdf_len,
        uint32_t page_index,
        uint32_t target_w,
        uint32_t& out_w,
        uint32_t& out_h,
        std::vector<uint8_t>& out_rgba
    ) -> bool {
        if (!render_win32_pdf_page_bgra(sha256, pdf_bytes, pdf_len, page_index, target_w, out_w, out_h, out_rgba, nullptr)) {
            return false;
        }
        // Convert BGRA8 -> RGBA8 in-place for Rust PDF exporter
        for (size_t i = 0; i + 3 < out_rgba.size(); i += 4) {
            std::swap(out_rgba[i], out_rgba[i + 2]);
        }
        return true;
    };
    host.file_exists = [](const std::string& path) { return win32_file_exists_utf8(path); };
    host.remove_file = [](const std::string& path) { return win32_remove_file_utf8(path); };
    host.load_image_file = [](const std::string& path) { return load_win32_image_file(path); };
    host.read_clipboard_image = [hwnd]() { return read_win32_clipboard_image(hwnd); };
    host.read_clipboard_text = [hwnd]() { return read_win32_clipboard_text(hwnd); };
    host.write_clipboard_text = [hwnd](const std::string& utf8) { write_win32_clipboard_text(hwnd, utf8); };
    host.set_ime_caret_rect = [hwnd, st = state.get()](float x, float y, float h) {
        st->ime_dip_x = x;
        st->ime_dip_y = y;
        st->ime_dip_h = h;
        set_win32_ime_caret(hwnd, st->dpi, x, y, h);
    };
    // Isolate crash-recovery drafts when multiple Swift note windows are open concurrently
    HANDLE primary_draft_mutex = CreateMutexW(nullptr, FALSE, L"Local\\SwiftNoteS_PrimaryDraft");
    const bool is_secondary_window = (primary_draft_mutex != nullptr && GetLastError() == ERROR_ALREADY_EXISTS);

    host.get_settings_path = []() { return get_win32_settings_path(); };
    host.get_draft_path = [is_secondary_window]() { return get_win32_draft_path(is_secondary_window); };
    host.is_system_dark_mode = []() { return query_windows_system_dark_mode(); };
    host.is_system_reduced_motion = []() { return query_windows_reduced_motion(); };
    host.is_system_high_contrast = []() { return query_windows_high_contrast(); };
    host.set_titlebar_dark = [hwnd](bool dark) { apply_titlebar_dark_mode(hwnd, dark); };
    host.toggle_fullscreen = [st = state.get()]() { st->toggle_fullscreen(); };
    host.set_window_title = [hwnd](const std::string& title) {
        const std::wstring w = utf8_to_wide(title);
        SetWindowTextW(hwnd, w.c_str());
    };
    host.request_close_window = [hwnd]() { PostMessageW(hwnd, WM_CLOSE, 0, 0); };
    host.request_redraw = [st = state.get()]() { st->dirty_frame = true; };
    host.now_ms = []() { return steady_now_ms(); };
    host.log_event = [](int level, const char* subsystem, const std::string& msg) {
        const DiagLevel lv = (level >= 2) ? DiagLevel::Error : (level == 1 ? DiagLevel::Warn : DiagLevel::Info);
        log_win32_diag(lv, subsystem, msg);
    };
    host.open_new_window = [](const std::string& path) { return spawn_win32_new_window(path); };
    host.print_pdf_file = [hwnd](const std::string& pdf_path, const std::string& job_title) {
        return print_win32_pdf_file(hwnd, pdf_path, job_title);
    };
    host.announce_a11y = [hwnd](const std::string& msg) {
        log_win32_diag(DiagLevel::Info, "A11Y", msg);
        NotifyWinEvent(EVENT_OBJECT_NAMECHANGE, hwnd, OBJID_CLIENT, CHILDID_SELF);
    };

    state->audio_engine = std::make_unique<Win32AudioEngine>();
    host.audio_start_record = [ae = state->audio_engine.get()]() { return ae->start_record(); };
    host.audio_stop_record = [ae = state->audio_engine.get()](uint32_t& sr, uint16_t& ch) { return ae->stop_record(sr, ch); };
    host.audio_play_wav = [ae = state->audio_engine.get()](const uint8_t* ptr, size_t len) { return ae->play_wav(ptr, len); };
    host.audio_stop_playback = [ae = state->audio_engine.get()]() { ae->stop_playback(); };

    state->updater = std::make_unique<Win32Updater>(hwnd, kWmAppUpdateState, SN_VERSION_STR);
    host.check_for_updates = [up = state->updater.get()](bool user_initiated) { up->check_for_updates(user_initiated); };
    host.get_update_status = [up = state->updater.get()]() { return up->status(); };
    host.apply_pending_update = [up = state->updater.get()]() { return up->apply_pending_update(); };

    state->app = std::make_unique<SwiftNoteApp>(std::move(host));
    state->app->attach_renderer(state->renderer.get());

    // Open file(s) passed on command line (skipping switches like --new-window)
    int argc = 0;
    if (LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc)) {
        bool opened_first = false;
        for (int i = 1; i < argc; ++i) {
            if (!argv[i] || argv[i][0] == L'\0') continue;
            if (std::wcscmp(argv[i], L"--new-window") == 0) continue;
            if (argv[i][0] == L'-') continue;
            const std::string path = wide_to_utf8(argv[i]);
            if (!opened_first) {
                state->app->open_startup_file(path);
                opened_first = true;
            } else {
                state->app->action_open_in_new_tab(path);
            }
        }
        LocalFree(argv);
    }

    ShowWindow(hwnd, cmd_show);
    UpdateWindow(hwnd);
    if (state->updater) {
        state->updater->check_for_updates(false);
    }

    // Ultra-responsive 0%-idle-CPU message, Auto-Save & low-latency render loop
    MSG msg{};
    bool running = true;
    while (running) {
        int burst = 0;
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT) {
                running = false;
                break;
            }
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
            if (++burst >= 4 && state->dirty_frame && state->app->is_active_inking()) {
                break;
            }
        }
        if (!running) break;

        state->app->tick_background_tasks();

        if (state->dirty_frame || state->app->needs_continuous_animation()) {
            state->dirty_frame = false;
            state->app->render_frame();
        } else {
            const DWORD wait_ms = static_cast<DWORD>(state->app->next_idle_wait_ms());
            MsgWaitForMultipleObjects(0, nullptr, FALSE, wait_ms, QS_ALLINPUT);
        }
    }

    RemovePropW(hwnd, MICROSOFT_TABLETPENSERVICE_PROPERTY);

    clear_win32_pdf_cache();
    state.reset();
    shutdown_win32_pdf_worker();
    if (primary_draft_mutex) {
        CloseHandle(primary_draft_mutex);
        primary_draft_mutex = nullptr;
    }
    log_win32_diag(DiagLevel::Info, "BOOT", "Swift note S shutting down cleanly");
    shutdown_win32_diagnostics();
    CoUninitialize();
    return 0;
}
