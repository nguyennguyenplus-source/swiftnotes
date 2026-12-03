#include "platform/win32/win32_updater.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <vector>

#include <bcrypt.h>
#include <shellapi.h>
#include <shlobj.h>
#include <winhttp.h>

namespace swiftnote {

namespace {

constexpr wchar_t kGitHubOwnerRepo[] = L"nguyennguyenplus-source/swiftnotes";
constexpr char    kDefaultReleaseUrl[] = "https://github.com/nguyennguyenplus-source/swiftnotes/releases/latest";

std::wstring utf8_to_wide_local(const std::string& s) {
    if (s.empty()) return {};
    const int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
    if (n <= 0) return {};
    std::wstring out(static_cast<size_t>(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), out.data(), n);
    return out;
}

std::string wide_to_utf8_local(const std::wstring& s) {
    if (s.empty()) return {};
    const int n = WideCharToMultiByte(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0, nullptr, nullptr);
    if (n <= 0) return {};
    std::string out(static_cast<size_t>(n), '\0');
    WideCharToMultiByte(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), out.data(), n, nullptr, nullptr);
    return out;
}

std::wstring lowercase_w(std::wstring s) {
    for (wchar_t& ch : s) {
        if (ch >= L'A' && ch <= L'Z') {
            ch = static_cast<wchar_t>(ch - L'A' + L'a');
        }
    }
    return s;
}

// Returns true when the running SwiftNoteS.exe resides inside the NSIS HKCU InstallDir.
bool detect_installed_build() {
    HKEY hkey = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\SwiftNoteS", 0, KEY_READ, &hkey) != ERROR_SUCCESS) {
        return false;
    }
    wchar_t buf[MAX_PATH]{};
    DWORD   bytes = sizeof(buf);
    DWORD   type = 0;
    const LSTATUS st = RegQueryValueExW(hkey, L"InstallDir", nullptr, &type, reinterpret_cast<BYTE*>(buf), &bytes);
    RegCloseKey(hkey);
    if (st != ERROR_SUCCESS || (type != REG_SZ && type != REG_EXPAND_SZ)) {
        return false;
    }
    std::wstring install_dir = lowercase_w(buf);
    while (!install_dir.empty() && (install_dir.back() == L'\\' || install_dir.back() == L'/')) {
        install_dir.pop_back();
    }
    if (install_dir.empty()) return false;

    wchar_t exe_buf[MAX_PATH]{};
    const DWORD exe_len = GetModuleFileNameW(nullptr, exe_buf, MAX_PATH);
    if (exe_len == 0 || exe_len >= MAX_PATH) return false;
    std::wstring exe_dir = lowercase_w(std::wstring(exe_buf, exe_len));
    const size_t slash = exe_dir.find_last_of(L"\\/");
    if (slash == std::wstring::npos) return false;
    exe_dir.resize(slash);

    return exe_dir == install_dir;
}

struct SemVer {
    int major = 0;
    int minor = 0;
    int patch = 0;
    bool valid = false;
};

SemVer parse_semver(const std::string& raw) {
    size_t i = 0;
    if (i < raw.size() && (raw[i] == 'v' || raw[i] == 'V')) {
        ++i;
    }
    auto read_int = [&](int& out) -> bool {
        if (i >= raw.size() || !std::isdigit(static_cast<unsigned char>(raw[i]))) return false;
        int val = 0;
        while (i < raw.size() && std::isdigit(static_cast<unsigned char>(raw[i]))) {
            val = val * 10 + (raw[i] - '0');
            ++i;
        }
        out = val;
        return true;
    };
    SemVer v{};
    if (!read_int(v.major)) return {};
    if (i >= raw.size() || raw[i] != '.') return {};
    ++i;
    if (!read_int(v.minor)) return {};
    if (i >= raw.size() || raw[i] != '.') return {};
    ++i;
    if (!read_int(v.patch)) return {};
    v.valid = true;
    return v;
}

bool is_remote_newer(const SemVer& remote, const SemVer& local) {
    if (!remote.valid || !local.valid) return false;
    if (remote.major != local.major) return remote.major > local.major;
    if (remote.minor != local.minor) return remote.minor > local.minor;
    return remote.patch > local.patch;
}

std::string normalize_version_str(const std::string& raw) {
    if (!raw.empty() && (raw[0] == 'v' || raw[0] == 'V')) {
        return raw.substr(1);
    }
    return raw;
}

// Extracts a JSON string value for `"key":"value"` starting at `from_pos`.
bool extract_json_string(const std::string& json, const char* key, size_t from_pos, std::string& out, size_t* out_end = nullptr) {
    const std::string needle = std::string("\"") + key + "\"";
    size_t pos = json.find(needle, from_pos);
    if (pos == std::string::npos) return false;
    pos += needle.size();
    while (pos < json.size() && (json[pos] == ' ' || json[pos] == '\t' || json[pos] == '\r' || json[pos] == '\n')) ++pos;
    if (pos >= json.size() || json[pos] != ':') return false;
    ++pos;
    while (pos < json.size() && (json[pos] == ' ' || json[pos] == '\t' || json[pos] == '\r' || json[pos] == '\n')) ++pos;
    if (pos >= json.size() || json[pos] != '"') return false;
    ++pos;

    std::string val;
    while (pos < json.size()) {
        const char ch = json[pos++];
        if (ch == '"') {
            out = std::move(val);
            if (out_end) *out_end = pos;
            return true;
        }
        if (ch == '\\' && pos < json.size()) {
            const char esc = json[pos++];
            switch (esc) {
            case '"':  val.push_back('"'); break;
            case '\\': val.push_back('\\'); break;
            case '/':  val.push_back('/'); break;
            case 'n':  val.push_back('\n'); break;
            case 'r':  val.push_back('\r'); break;
            case 't':  val.push_back('\t'); break;
            default:   val.push_back(esc); break;
            }
        } else {
            val.push_back(ch);
        }
    }
    return false;
}

bool ends_with_ci(const std::string& s, const char* suffix) {
    const size_t slen = std::strlen(suffix);
    if (s.size() < slen) return false;
    const size_t off = s.size() - slen;
    for (size_t i = 0; i < slen; ++i) {
        if (std::tolower(static_cast<unsigned char>(s[off + i])) !=
            std::tolower(static_cast<unsigned char>(suffix[i]))) {
            return false;
        }
    }
    return true;
}

struct ParsedRelease {
    std::string tag_name;
    std::string html_url;
    std::string setup_url;
    std::string sha_url;
};

bool parse_github_release_json(const std::string& json, ParsedRelease& out) {
    if (!extract_json_string(json, "tag_name", 0, out.tag_name)) {
        return false;
    }
    if (!extract_json_string(json, "html_url", 0, out.html_url)) {
        out.html_url = kDefaultReleaseUrl;
    }
    const size_t assets_pos = json.find("\"assets\"");
    if (assets_pos == std::string::npos) {
        return true;
    }
    size_t cursor = assets_pos;
    for (int iter = 0; iter < 32; ++iter) {
        std::string name;
        size_t      name_end = 0;
        if (!extract_json_string(json, "name", cursor, name, &name_end)) {
            break;
        }
        std::string dl_url;
        size_t      dl_end = name_end;
        if (extract_json_string(json, "browser_download_url", name_end, dl_url, &dl_end)) {
            if (ends_with_ci(name, "-win64-setup.exe")) {
                out.setup_url = dl_url;
            } else if (ends_with_ci(name, "-win64-setup.exe.sha256")) {
                out.sha_url = dl_url;
            }
            cursor = dl_end;
        } else {
            cursor = name_end;
        }
    }
    return true;
}

struct WinHttpHandle {
    HINTERNET h = nullptr;
    ~WinHttpHandle() {
        if (h) WinHttpCloseHandle(h);
    }
    WinHttpHandle() = default;
    explicit WinHttpHandle(HINTERNET handle) : h(handle) {}
    WinHttpHandle(const WinHttpHandle&) = delete;
    WinHttpHandle& operator=(const WinHttpHandle&) = delete;
};

template <typename OnChunk>
bool http_get_stream(
    const std::wstring& url,
    const std::wstring& user_agent,
    const std::wstring& extra_headers,
    const std::atomic<bool>& cancel,
    uint64_t& out_content_length,
    OnChunk&& on_chunk,
    std::string& out_error
) {
    URL_COMPONENTS uc{};
    uc.dwStructSize = sizeof(uc);
    wchar_t host[256]{};
    wchar_t path[2048]{};
    uc.lpszHostName = host;
    uc.dwHostNameLength = static_cast<DWORD>(std::size(host));
    uc.lpszUrlPath = path;
    uc.dwUrlPathLength = static_cast<DWORD>(std::size(path));

    if (!WinHttpCrackUrl(url.c_str(), static_cast<DWORD>(url.size()), 0, &uc)) {
        out_error = "Invalid URL";
        return false;
    }

    WinHttpHandle session(WinHttpOpen(
        user_agent.c_str(),
        WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
        WINHTTP_NO_PROXY_NAME,
        WINHTTP_NO_PROXY_BYPASS,
        0
    ));
    if (!session.h) {
        session.h = WinHttpOpen(
            user_agent.c_str(),
            WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
            WINHTTP_NO_PROXY_NAME,
            WINHTTP_NO_PROXY_BYPASS,
            0
        );
    }
    if (!session.h) {
        out_error = "WinHttpOpen failed";
        return false;
    }

    WinHttpSetTimeouts(session.h, 8000, 10000, 10000, 20000);

    WinHttpHandle conn(WinHttpConnect(session.h, host, uc.nPort, 0));
    if (!conn.h) {
        out_error = "Connection failed";
        return false;
    }

    const DWORD flags = (uc.nScheme == INTERNET_SCHEME_HTTPS) ? WINHTTP_FLAG_SECURE : 0;
    WinHttpHandle req(WinHttpOpenRequest(
        conn.h, L"GET", path, nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, flags
    ));
    if (!req.h) {
        out_error = "WinHttpOpenRequest failed";
        return false;
    }

    DWORD redir_policy = WINHTTP_OPTION_REDIRECT_POLICY_ALWAYS;
    WinHttpSetOption(req.h, WINHTTP_OPTION_REDIRECT_POLICY, &redir_policy, sizeof(redir_policy));

    if (!extra_headers.empty()) {
        WinHttpAddRequestHeaders(req.h, extra_headers.c_str(), static_cast<DWORD>(extra_headers.size()), WINHTTP_ADDREQ_FLAG_ADD);
    }

    if (!WinHttpSendRequest(req.h, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) ||
        !WinHttpReceiveResponse(req.h, nullptr)) {
        out_error = "Network request failed";
        return false;
    }

    DWORD status_code = 0;
    DWORD sc_size = sizeof(status_code);
    WinHttpQueryHeaders(
        req.h,
        WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
        WINHTTP_HEADER_NAME_BY_INDEX,
        &status_code,
        &sc_size,
        WINHTTP_NO_HEADER_INDEX
    );
    if (status_code < 200 || status_code >= 300) {
        out_error = "HTTP " + std::to_string(status_code);
        return false;
    }

    wchar_t cl_buf[64]{};
    DWORD   cl_size = sizeof(cl_buf);
    out_content_length = 0;
    if (WinHttpQueryHeaders(req.h, WINHTTP_QUERY_CONTENT_LENGTH, WINHTTP_HEADER_NAME_BY_INDEX, cl_buf, &cl_size, WINHTTP_NO_HEADER_INDEX)) {
        out_content_length = static_cast<uint64_t>(_wcstoui64(cl_buf, nullptr, 10));
    }

    std::array<char, 65536> buf{};
    for (;;) {
        if (cancel.load(std::memory_order_relaxed)) {
            out_error = "Cancelled";
            return false;
        }
        DWORD avail = 0;
        if (!WinHttpQueryDataAvailable(req.h, &avail)) {
            out_error = "Read error";
            return false;
        }
        if (avail == 0) {
            break;
        }
        const DWORD to_read = std::min<DWORD>(avail, static_cast<DWORD>(buf.size()));
        DWORD       read = 0;
        if (!WinHttpReadData(req.h, buf.data(), to_read, &read)) {
            out_error = "Read error";
            return false;
        }
        if (read == 0) break;
        if (!on_chunk(buf.data(), read)) {
            out_error = "Write error";
            return false;
        }
    }
    return true;
}

bool http_get_string(
    const std::wstring& url,
    const std::wstring& user_agent,
    const std::wstring& extra_headers,
    const std::atomic<bool>& cancel,
    std::string& out_body,
    std::string& out_error
) {
    out_body.clear();
    uint64_t cl = 0;
    return http_get_stream(
        url,
        user_agent,
        extra_headers,
        cancel,
        cl,
        [&](const char* data, DWORD len) {
            if (out_body.size() + len > 2u * 1024u * 1024u) return false;
            out_body.append(data, len);
            return true;
        },
        out_error
    );
}

bool compute_file_sha256_hex(const std::wstring& path, std::string& out_hex) {
    HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
    if (file == INVALID_HANDLE_VALUE) return false;

    BCRYPT_ALG_HANDLE  alg = nullptr;
    BCRYPT_HASH_HANDLE hash = nullptr;
    bool ok = false;

    if (BCryptOpenAlgorithmProvider(&alg, BCRYPT_SHA256_ALGORITHM, nullptr, 0) == 0) {
        DWORD obj_len = 0, res_len = 0;
        if (BCryptGetProperty(alg, BCRYPT_OBJECT_LENGTH, reinterpret_cast<PUCHAR>(&obj_len), sizeof(obj_len), &res_len, 0) == 0) {
            std::vector<UCHAR> hash_obj(obj_len);
            if (BCryptCreateHash(alg, &hash, hash_obj.data(), obj_len, nullptr, 0, 0) == 0) {
                std::array<UCHAR, 65536> buf{};
                DWORD read = 0;
                bool io_ok = true;
                while (ReadFile(file, buf.data(), static_cast<DWORD>(buf.size()), &read, nullptr)) {
                    if (read == 0) break;
                    if (BCryptHashData(hash, buf.data(), read, 0) != 0) {
                        io_ok = false;
                        break;
                    }
                }
                std::array<UCHAR, 32> digest{};
                if (io_ok && BCryptFinishHash(hash, digest.data(), static_cast<ULONG>(digest.size()), 0) == 0) {
                    static constexpr char kHex[] = "0123456789abcdef";
                    out_hex.clear();
                    out_hex.reserve(64);
                    for (UCHAR b : digest) {
                        out_hex.push_back(kHex[(b >> 4) & 0xF]);
                        out_hex.push_back(kHex[b & 0xF]);
                    }
                    ok = true;
                }
            }
        }
    }

    if (hash) BCryptDestroyHash(hash);
    if (alg) BCryptCloseAlgorithmProvider(alg, 0);
    CloseHandle(file);
    return ok;
}

std::string extract_sha256_hex(const std::string& text) {
    std::string hex;
    for (char ch : text) {
        const unsigned char uch = static_cast<unsigned char>(ch);
        if (std::isxdigit(uch)) {
            hex.push_back(static_cast<char>(std::tolower(uch)));
            if (hex.size() == 64) return hex;
        } else {
            hex.clear();
        }
    }
    return {};
}

std::wstring get_updates_dir() {
    PWSTR local_app_data = nullptr;
    std::wstring base;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &local_app_data)) && local_app_data) {
        base = local_app_data;
        CoTaskMemFree(local_app_data);
    } else {
        return {};
    }
    const std::wstring dir = base + L"\\SwiftNoteS\\updates";
    SHCreateDirectoryExW(nullptr, dir.c_str(), nullptr);
    return dir;
}

} // namespace

Win32Updater::Win32Updater(HWND notify_hwnd, UINT notify_msg, std::string current_version)
    : notify_hwnd_(notify_hwnd),
      notify_msg_(notify_msg),
      current_version_(std::move(current_version)) {
    status_.is_installed_build = detect_installed_build();
}

Win32Updater::~Win32Updater() {
    cancel_.store(true, std::memory_order_release);
    if (worker_.joinable()) {
        worker_.join();
    }
}

UpdateStatus Win32Updater::status() const {
    std::lock_guard<std::mutex> lk(mu_);
    return status_;
}

void Win32Updater::set_status(UpdateStatus next) {
    {
        std::lock_guard<std::mutex> lk(mu_);
        status_ = std::move(next);
    }
    notify_ui();
}

void Win32Updater::notify_ui() {
    if (notify_hwnd_ && notify_msg_ != 0) {
        PostMessageW(notify_hwnd_, notify_msg_, 0, 0);
    }
}

void Win32Updater::check_for_updates(bool user_initiated) {
    if (busy_.exchange(true, std::memory_order_acq_rel)) {
        return;
    }
    if (worker_.joinable()) {
        worker_.join();
    }
    cancel_.store(false, std::memory_order_release);
    worker_ = std::thread([this, user_initiated]() {
        worker_proc(user_initiated);
        busy_.store(false, std::memory_order_release);
    });
}

void Win32Updater::worker_proc(bool user_initiated) {
    const bool installed = detect_installed_build();
    UpdateStatus st{};
    st.state = UpdateState::Checking;
    st.is_installed_build = installed;
    st.user_initiated = user_initiated;
    set_status(st);

    const std::wstring ua = L"SwiftNoteS/" + utf8_to_wide_local(current_version_);
    const std::wstring api_url = std::wstring(L"https://api.github.com/repos/") + kGitHubOwnerRepo + L"/releases/latest";

    std::string json;
    std::string err;
    if (!http_get_string(api_url, ua, L"Accept: application/vnd.github+json\r\n", cancel_, json, err)) {
        st.state = UpdateState::Error;
        st.error_message = err;
        set_status(st);
        return;
    }

    ParsedRelease rel{};
    if (!parse_github_release_json(json, rel)) {
        st.state = UpdateState::Error;
        st.error_message = "Invalid release metadata";
        set_status(st);
        return;
    }

    const SemVer remote_v = parse_semver(rel.tag_name);
    const SemVer local_v = parse_semver(current_version_);
    st.latest_version = normalize_version_str(rel.tag_name);
    st.release_url = rel.html_url;

    if (!is_remote_newer(remote_v, local_v)) {
        st.state = UpdateState::UpToDate;
        set_status(st);
        return;
    }

    if (!installed || rel.setup_url.empty() || rel.sha_url.empty()) {
        st.state = UpdateState::AvailablePortable;
        set_status(st);
        return;
    }

    const std::wstring updates_dir = get_updates_dir();
    if (updates_dir.empty()) {
        st.state = UpdateState::AvailablePortable;
        set_status(st);
        return;
    }

    std::string sha_body;
    if (!http_get_string(utf8_to_wide_local(rel.sha_url), ua, {}, cancel_, sha_body, err)) {
        st.state = UpdateState::Error;
        st.error_message = err;
        set_status(st);
        return;
    }
    const std::string expected_sha = extract_sha256_hex(sha_body);
    if (expected_sha.size() != 64) {
        st.state = UpdateState::Error;
        st.error_message = "Invalid SHA-256 manifest";
        set_status(st);
        return;
    }

    const std::wstring final_exe = updates_dir + L"\\SwiftNoteS-v" + utf8_to_wide_local(st.latest_version) + L"-win64-setup.exe";
    std::string        existing_sha;
    if (GetFileAttributesW(final_exe.c_str()) != INVALID_FILE_ATTRIBUTES &&
        compute_file_sha256_hex(final_exe, existing_sha) &&
        existing_sha == expected_sha) {
        {
            std::lock_guard<std::mutex> lk(mu_);
            downloaded_installer_path_ = final_exe;
        }
        st.state = UpdateState::ReadyToInstall;
        st.download_progress = 1.0f;
        set_status(st);
        return;
    }

    st.state = UpdateState::Downloading;
    st.download_progress = 0.0f;
    set_status(st);

    const std::wstring part_exe = final_exe + L".part";
    HANDLE             out_file = CreateFileW(part_exe.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (out_file == INVALID_HANDLE_VALUE) {
        st.state = UpdateState::Error;
        st.error_message = "Cannot create update file";
        set_status(st);
        return;
    }

    uint64_t content_len = 0;
    uint64_t downloaded = 0;
    int      last_pct = -1;
    const bool dl_ok = http_get_stream(
        utf8_to_wide_local(rel.setup_url),
        ua,
        {},
        cancel_,
        content_len,
        [&](const char* data, DWORD len) {
            DWORD written = 0;
            if (!WriteFile(out_file, data, len, &written, nullptr) || written != len) {
                return false;
            }
            downloaded += len;
            if (content_len > 0) {
                const int pct = static_cast<int>((downloaded * 100ULL) / content_len);
                if (pct >= last_pct + 5 || pct == 100) {
                    last_pct = pct;
                    st.download_progress = std::clamp(static_cast<float>(downloaded) / static_cast<float>(content_len), 0.0f, 1.0f);
                    set_status(st);
                }
            }
            return true;
        },
        err
    );
    CloseHandle(out_file);

    if (!dl_ok) {
        DeleteFileW(part_exe.c_str());
        st.state = UpdateState::Error;
        st.error_message = err;
        set_status(st);
        return;
    }

    std::string actual_sha;
    if (!compute_file_sha256_hex(part_exe, actual_sha) || actual_sha != expected_sha) {
        DeleteFileW(part_exe.c_str());
        st.state = UpdateState::Error;
        st.error_message = "Checksum mismatch";
        set_status(st);
        return;
    }

    if (!MoveFileExW(part_exe.c_str(), final_exe.c_str(), MOVEFILE_REPLACE_EXISTING)) {
        DeleteFileW(part_exe.c_str());
        st.state = UpdateState::Error;
        st.error_message = "Failed to stage installer";
        set_status(st);
        return;
    }

    {
        std::lock_guard<std::mutex> lk(mu_);
        downloaded_installer_path_ = final_exe;
    }
    st.state = UpdateState::ReadyToInstall;
    st.download_progress = 1.0f;
    set_status(st);
}

bool Win32Updater::apply_pending_update() {
    UpdateStatus st;
    std::wstring installer;
    {
        std::lock_guard<std::mutex> lk(mu_);
        st = status_;
        installer = downloaded_installer_path_;
    }

    if (st.state == UpdateState::AvailablePortable) {
        const std::string url = st.release_url.empty() ? std::string(kDefaultReleaseUrl) : st.release_url;
        ShellExecuteW(nullptr, L"open", utf8_to_wide_local(url).c_str(), nullptr, nullptr, SW_SHOWNORMAL);
        return false;
    }

    if (st.state == UpdateState::ReadyToInstall && !installer.empty()) {
        const HINSTANCE res = ShellExecuteW(nullptr, L"open", installer.c_str(), L"/S /RELAUNCH", nullptr, SW_HIDE);
        return reinterpret_cast<INT_PTR>(res) > 32;
    }

    return false;
}

} // namespace swiftnote
