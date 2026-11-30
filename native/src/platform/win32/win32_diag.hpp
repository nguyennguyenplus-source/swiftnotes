#pragma once

#include <cstdint>
#include <string>

namespace swiftnote {

enum class DiagLevel : uint8_t {
    Info = 0,
    Warn = 1,
    Error = 2,
};

// Initializes the local rotating diagnostics logger (%LOCALAPPDATA%\SwiftNoteS\logs\swiftnote.log)
// and optionally installs a lazy dbghelp.dll crash minidump handler (%LOCALAPPDATA%\SwiftNoteS\crashes\).
// Passing a non-empty `custom_base_dir` overrides the root directory (used by automated tests).
void init_win32_diagnostics(
    const std::wstring& custom_base_dir = {},
    uint64_t            max_log_bytes = 2ull * 1024ull * 1024ull,
    bool                install_crash_handler = true
);

// Appends one timestamped UTF-8 diagnostic line (thread-safe, size-bounded rotation).
// Never call from per-frame or 240Hz stylus hot paths; reserved for lifecycle & fault events.
void log_win32_diag(DiagLevel level, const char* subsystem, const std::string& message);

// Returns the active UTF-16 path to `swiftnote.log` (empty if not initialized).
std::wstring get_win32_log_path();

// Flushes & closes the diagnostics log and restores any previous unhandled exception filter.
void shutdown_win32_diagnostics();

} // namespace swiftnote
