#pragma once

#include <atomic>
#include <mutex>
#include <string>
#include <thread>

#include <windows.h>

#include "swiftnote/types.hpp"

namespace swiftnote {

// Zero-dependency Win32 background auto-updater:
// - Checks GitHub Releases API once on startup (or when user clicks Check for Updates)
// - Downloads NSIS setup.exe + .sha256 in the background via WinHTTP
// - Verifies SHA-256 via Windows CNG (BCrypt)
// - Launches setup.exe /S /RELAUNCH when user clicks "Restart to Update"
// - Falls back to opening GitHub Release URL in browser for portable .zip builds
class Win32Updater {
public:
    Win32Updater(HWND notify_hwnd, UINT notify_msg, std::string current_version);
    ~Win32Updater();

    Win32Updater(const Win32Updater&) = delete;
    Win32Updater& operator=(const Win32Updater&) = delete;

    void         check_for_updates(bool user_initiated);
    UpdateStatus status() const;
    bool         apply_pending_update();

private:
    void worker_proc(bool user_initiated);
    void set_status(UpdateStatus next);
    void notify_ui();

    HWND                 notify_hwnd_ = nullptr;
    UINT                 notify_msg_ = 0;
    std::string          current_version_;
    mutable std::mutex   mu_;
    UpdateStatus         status_{};
    std::wstring         downloaded_installer_path_;
    std::thread          worker_;
    std::atomic<bool>    cancel_{false};
    std::atomic<bool>    busy_{false};
};

} // namespace swiftnote
