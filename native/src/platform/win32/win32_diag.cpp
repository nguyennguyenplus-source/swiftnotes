#include "platform/win32/win32_diag.hpp"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <shlobj.h>

#include <algorithm>
#include <cstdio>
#include <mutex>
#include <string>
#include <vector>

namespace swiftnote {
namespace {

constexpr uint32_t kMaxRotatedLogs = 2; // swiftnote.log + swiftnote.1.log + swiftnote.2.log
constexpr size_t   kMaxCrashDumps = 5;

#ifndef SN_VERSION_STR
#define SN_VERSION_STR "0.7.0"
#endif

// Minimal ABI-compatible definitions for lazy `dbghelp.dll` MiniDumpWriteDump (zero static link!).
#pragma pack(push, 4)
struct MinidumpExceptionInformation {
    DWORD               ThreadId;
    PEXCEPTION_POINTERS ExceptionPointers;
    BOOL                ClientPointers;
};
#pragma pack(pop)

using MiniDumpWriteDumpFn = BOOL(WINAPI*)(
    HANDLE                        hProcess,
    DWORD                         ProcessId,
    HANDLE                        hFile,
    DWORD                         DumpType,
    MinidumpExceptionInformation* ExceptionParam,
    void*                         UserStreamParam,
    void*                         CallbackParam
);

struct DiagState {
    std::mutex                    mu;
    bool                          initialized = false;
    std::wstring                  logs_dir;
    std::wstring                  crashes_dir;
    std::wstring                  log_path;
    uint64_t                      max_log_bytes = 2ull * 1024ull * 1024ull;
    HANDLE                        log_handle = INVALID_HANDLE_VALUE;
    uint64_t                      current_bytes = 0;
    bool                          crash_filter_installed = false;
    LPTOP_LEVEL_EXCEPTION_FILTER  prev_filter = nullptr;
};

DiagState& diag_state() {
    static DiagState s;
    return s;
}

std::string wide_to_utf8_diag(const std::wstring& w) {
    if (w.empty()) return {};
    const int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr);
    if (n <= 0) return {};
    std::string out(static_cast<size_t>(n), '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), out.data(), n, nullptr, nullptr);
    return out;
}

void ensure_dir_exists(const std::wstring& dir) {
    if (dir.empty()) return;
    CreateDirectoryW(dir.c_str(), nullptr);
}

std::wstring default_base_dir() {
    PWSTR local_app_data = nullptr;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_LocalAppData, KF_FLAG_CREATE, nullptr, &local_app_data)) &&
        local_app_data != nullptr) {
        std::wstring base(local_app_data);
        CoTaskMemFree(local_app_data);
        base += L"\\SwiftNoteS";
        return base;
    }
    wchar_t tmp[MAX_PATH]{};
    const DWORD n = GetTempPathW(MAX_PATH, tmp);
    if (n > 0 && n < MAX_PATH) {
        return std::wstring(tmp, n) + L"SwiftNoteS";
    }
    return L"SwiftNoteS";
}

void close_log_locked(DiagState& st) {
    if (st.log_handle != INVALID_HANDLE_VALUE) {
        CloseHandle(st.log_handle);
        st.log_handle = INVALID_HANDLE_VALUE;
    }
}

void open_log_locked(DiagState& st) {
    close_log_locked(st);
    st.current_bytes = 0;
    if (st.log_path.empty()) return;
    HANDLE h = CreateFileW(
        st.log_path.c_str(),
        FILE_APPEND_DATA | FILE_READ_ATTRIBUTES,
        FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
        nullptr,
        OPEN_ALWAYS,
        FILE_ATTRIBUTE_NORMAL,
        nullptr
    );
    if (h == INVALID_HANDLE_VALUE) return;
    LARGE_INTEGER sz{};
    if (GetFileSizeEx(h, &sz) && sz.QuadPart >= 0) {
        st.current_bytes = static_cast<uint64_t>(sz.QuadPart);
    }
    st.log_handle = h;
}

void rotate_logs_locked(DiagState& st) {
    close_log_locked(st);
    for (uint32_t i = kMaxRotatedLogs; i >= 1; --i) {
        const std::wstring dst = st.logs_dir + L"\\swiftnote." + std::to_wstring(i) + L".log";
        const std::wstring src = (i == 1)
            ? st.log_path
            : (st.logs_dir + L"\\swiftnote." + std::to_wstring(i - 1) + L".log");
        MoveFileExW(src.c_str(), dst.c_str(), MOVEFILE_REPLACE_EXISTING);
    }
    open_log_locked(st);
}

void prune_old_crash_dumps(const std::wstring& crashes_dir) {
    if (crashes_dir.empty()) return;
    WIN32_FIND_DATAW fd{};
    const std::wstring pattern = crashes_dir + L"\\SwiftNoteS_*.dmp";
    HANDLE hFind = FindFirstFileW(pattern.c_str(), &fd);
    if (hFind == INVALID_HANDLE_VALUE) return;

    struct DumpEntry {
        std::wstring name;
        uint64_t     write_time;
    };
    std::vector<DumpEntry> dumps;
    do {
        if ((fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) == 0) {
            const uint64_t t =
                (static_cast<uint64_t>(fd.ftLastWriteTime.dwHighDateTime) << 32) |
                static_cast<uint64_t>(fd.ftLastWriteTime.dwLowDateTime);
            dumps.push_back({fd.cFileName, t});
        }
    } while (FindNextFileW(hFind, &fd));
    FindClose(hFind);

    if (dumps.size() <= kMaxCrashDumps) return;
    std::sort(dumps.begin(), dumps.end(), [](const DumpEntry& a, const DumpEntry& b) {
        return a.write_time > b.write_time; // newest first
    });
    for (size_t i = kMaxCrashDumps; i < dumps.size(); ++i) {
        const std::wstring full = crashes_dir + L"\\" + dumps[i].name;
        DeleteFileW(full.c_str());
    }
}

LONG WINAPI swiftnote_unhandled_exception_filter(EXCEPTION_POINTERS* ep) {
    DiagState& st = diag_state();
    std::wstring dump_path;
    const DWORD exc_code = (ep && ep->ExceptionRecord) ? ep->ExceptionRecord->ExceptionCode : 0u;

    if (!st.crashes_dir.empty()) {
        SYSTEMTIME now{};
        GetLocalTime(&now);
        wchar_t fname[128]{};
        std::swprintf(
            fname,
            sizeof(fname) / sizeof(fname[0]),
            L"\\SwiftNoteS_%hs_%04u%02u%02u_%02u%02u%02u.dmp",
            SN_VERSION_STR,
            now.wYear,
            now.wMonth,
            now.wDay,
            now.wHour,
            now.wMinute,
            now.wSecond
        );
        dump_path = st.crashes_dir + fname;

        HMODULE dbghelp = LoadLibraryW(L"dbghelp.dll");
        if (dbghelp) {
            auto write_dump = reinterpret_cast<MiniDumpWriteDumpFn>(
                GetProcAddress(dbghelp, "MiniDumpWriteDump")
            );
            if (write_dump) {
                HANDLE hDump = CreateFileW(
                    dump_path.c_str(),
                    GENERIC_WRITE,
                    0,
                    nullptr,
                    CREATE_ALWAYS,
                    FILE_ATTRIBUTE_NORMAL,
                    nullptr
                );
                if (hDump != INVALID_HANDLE_VALUE) {
                    MinidumpExceptionInformation mei{};
                    mei.ThreadId = GetCurrentThreadId();
                    mei.ExceptionPointers = ep;
                    mei.ClientPointers = FALSE;
                    constexpr DWORD kMiniDumpNormal = 0x00000000u;
                    write_dump(
                        GetCurrentProcess(),
                        GetCurrentProcessId(),
                        hDump,
                        kMiniDumpNormal,
                        ep ? &mei : nullptr,
                        nullptr,
                        nullptr
                    );
                    CloseHandle(hDump);
                    prune_old_crash_dumps(st.crashes_dir);
                }
            }
            FreeLibrary(dbghelp);
        }
    }

    char msg[512]{};
    std::snprintf(
        msg,
        sizeof(msg),
        "Unhandled exception 0x%08lX (minidump=%s)",
        static_cast<unsigned long>(exc_code),
        dump_path.empty() ? "none" : wide_to_utf8_diag(dump_path).c_str()
    );
    log_win32_diag(DiagLevel::Error, "CRASH", msg);
    return EXCEPTION_CONTINUE_SEARCH;
}

const char* level_tag(DiagLevel level) noexcept {
    switch (level) {
        case DiagLevel::Info:  return "INFO";
        case DiagLevel::Warn:  return "WARN";
        case DiagLevel::Error: return "ERROR";
    }
    return "INFO";
}

} // namespace

void init_win32_diagnostics(
    const std::wstring& custom_base_dir,
    uint64_t            max_log_bytes,
    bool                install_crash_handler
) {
    DiagState& st = diag_state();
    std::lock_guard<std::mutex> lock(st.mu);
    close_log_locked(st);

    const std::wstring base = custom_base_dir.empty() ? default_base_dir() : custom_base_dir;
    ensure_dir_exists(base);
    st.logs_dir = base + L"\\logs";
    st.crashes_dir = base + L"\\crashes";
    ensure_dir_exists(st.logs_dir);
    ensure_dir_exists(st.crashes_dir);
    st.log_path = st.logs_dir + L"\\swiftnote.log";
    st.max_log_bytes = std::max<uint64_t>(256ull, max_log_bytes);
    open_log_locked(st);
    st.initialized = true;

    if (install_crash_handler && !st.crash_filter_installed) {
        st.prev_filter = SetUnhandledExceptionFilter(swiftnote_unhandled_exception_filter);
        st.crash_filter_installed = true;
    }
}

void log_win32_diag(DiagLevel level, const char* subsystem, const std::string& message) {
    DiagState& st = diag_state();
    std::lock_guard<std::mutex> lock(st.mu);
    if (!st.initialized) return;
    if (st.log_handle == INVALID_HANDLE_VALUE) {
        open_log_locked(st);
        if (st.log_handle == INVALID_HANDLE_VALUE) return;
    }

    SYSTEMTIME now{};
    GetLocalTime(&now);
    char prefix[96]{};
    const int pn = std::snprintf(
        prefix,
        sizeof(prefix),
        "%04u-%02u-%02u %02u:%02u:%02u.%03u [%s] [%s] ",
        now.wYear,
        now.wMonth,
        now.wDay,
        now.wHour,
        now.wMinute,
        now.wSecond,
        now.wMilliseconds,
        level_tag(level),
        (subsystem && subsystem[0] != '\0') ? subsystem : "APP"
    );

    std::string line;
    line.reserve(static_cast<size_t>(std::max(0, pn)) + message.size() + 2u);
    if (pn > 0) {
        line.append(prefix, static_cast<size_t>(pn));
    }
    for (char ch : message) {
        if (ch == '\r' || ch == '\n') {
            line.push_back(' ');
        } else {
            line.push_back(ch);
        }
    }
    line.push_back('\n');

    if (st.current_bytes > 0 && st.current_bytes + line.size() > st.max_log_bytes) {
        rotate_logs_locked(st);
        if (st.log_handle == INVALID_HANDLE_VALUE) return;
    }

    DWORD written = 0;
    if (WriteFile(st.log_handle, line.data(), static_cast<DWORD>(line.size()), &written, nullptr)) {
        st.current_bytes += written;
    }
}

std::wstring get_win32_log_path() {
    DiagState& st = diag_state();
    std::lock_guard<std::mutex> lock(st.mu);
    return st.log_path;
}

void shutdown_win32_diagnostics() {
    DiagState& st = diag_state();
    std::lock_guard<std::mutex> lock(st.mu);
    if (st.crash_filter_installed) {
        SetUnhandledExceptionFilter(st.prev_filter);
        st.prev_filter = nullptr;
        st.crash_filter_installed = false;
    }
    close_log_locked(st);
    st.initialized = false;
}

} // namespace swiftnote
