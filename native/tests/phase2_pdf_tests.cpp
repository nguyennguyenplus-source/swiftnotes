#include "platform/win32/win32_diag.hpp"
#include "platform/win32/win32_pdf.hpp"
#include "swiftnote/app.hpp"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <objbase.h>

#include <climits>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <type_traits>
#include <vector>

static_assert(std::is_standard_layout_v<SnRect>, "SnRect must be standard-layout for C-ABI");
static_assert(std::is_standard_layout_v<SnColor>, "SnColor must be standard-layout for C-ABI");
static_assert(std::is_standard_layout_v<SnBrushStyle>, "SnBrushStyle must be standard-layout for C-ABI");
static_assert(std::is_standard_layout_v<SnInputSample>, "SnInputSample must be standard-layout for C-ABI");
static_assert(std::is_standard_layout_v<SnStrokePoint>, "SnStrokePoint must be standard-layout for C-ABI");
static_assert(std::is_standard_layout_v<SnStrokeView>, "SnStrokeView must be standard-layout for C-ABI");
static_assert(std::is_standard_layout_v<SnImageView>, "SnImageView must be standard-layout for C-ABI");
static_assert(std::is_standard_layout_v<SnShapeEdge>, "SnShapeEdge must be standard-layout for C-ABI");
static_assert(std::is_standard_layout_v<SnShapeView>, "SnShapeView must be standard-layout for C-ABI");
static_assert(std::is_standard_layout_v<SnTextView>, "SnTextView must be standard-layout for C-ABI");
static_assert(std::is_standard_layout_v<SnSelectionInfo>, "SnSelectionInfo must be standard-layout for C-ABI");
static_assert(std::is_standard_layout_v<SnPageInfo>, "SnPageInfo must be standard-layout for C-ABI");
static_assert(std::is_standard_layout_v<SnToolState>, "SnToolState must be standard-layout for C-ABI");
static_assert(std::is_standard_layout_v<SnShortcuts>, "SnShortcuts must be standard-layout for C-ABI");
static_assert(std::is_standard_layout_v<SnCommitResult>, "SnCommitResult must be standard-layout for C-ABI");
static_assert(std::is_standard_layout_v<SnEraseResult>, "SnEraseResult must be standard-layout for C-ABI");
static_assert(std::is_standard_layout_v<SnDirtyResult>, "SnDirtyResult must be standard-layout for C-ABI");
static_assert(std::is_standard_layout_v<SnPoint2D>, "SnPoint2D must be standard-layout for C-ABI");
static_assert(std::is_standard_layout_v<SnVaultSettings>, "SnVaultSettings must be standard-layout for C-ABI");
static_assert(std::is_standard_layout_v<SnLibraryEntry>, "SnLibraryEntry must be standard-layout for C-ABI");
static_assert(std::is_standard_layout_v<SnOutlineItem>, "SnOutlineItem must be standard-layout for C-ABI");
static_assert(std::is_standard_layout_v<SnInkPrefs>, "SnInkPrefs must be standard-layout for C-ABI");
static_assert(std::is_standard_layout_v<SnSearchHit>, "SnSearchHit must be standard-layout for C-ABI");
static_assert(std::is_standard_layout_v<SnAudioClipInfo>, "SnAudioClipInfo must be standard-layout for C-ABI");
static_assert(std::is_standard_layout_v<SnUiPrefs>, "SnUiPrefs must be standard-layout for C-ABI");
static_assert(std::is_standard_layout_v<SnAbiLayout>, "SnAbiLayout must be standard-layout for C-ABI");

namespace {

int g_failures = 0;

#define CHECK(cond, msg)                                                      \
    do {                                                                      \
        if (!(cond)) {                                                        \
            std::fprintf(stderr, "[FAIL] %s:%d: %s\n", __FILE__, __LINE__, msg); \
            ++g_failures;                                                     \
        }                                                                     \
    } while (0)

void write_u16(std::vector<uint8_t>& buf, size_t off, uint16_t v) {
    buf[off + 0] = static_cast<uint8_t>(v & 0xFFu);
    buf[off + 1] = static_cast<uint8_t>((v >> 8) & 0xFFu);
}

void write_u32(std::vector<uint8_t>& buf, size_t off, uint32_t v) {
    buf[off + 0] = static_cast<uint8_t>(v & 0xFFu);
    buf[off + 1] = static_cast<uint8_t>((v >> 8) & 0xFFu);
    buf[off + 2] = static_cast<uint8_t>((v >> 16) & 0xFFu);
    buf[off + 3] = static_cast<uint8_t>((v >> 24) & 0xFFu);
}

std::wstring utf8_to_wide_test(const std::string& s) {
    if (s.empty()) return {};
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
    std::wstring w(static_cast<size_t>(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), w.data(), n);
    return w;
}

std::string wide_to_utf8_test(const std::wstring& w) {
    if (w.empty()) return {};
    int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr);
    std::string s(static_cast<size_t>(n), '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), s.data(), n, nullptr, nullptr);
    return s;
}

std::string build_minimal_valid_pdf_sized(int w_pt, int h_pt) {
    // Valid PDF 1.4 with 1 custom-sized page and proper xref table.
    std::string pdf = "%PDF-1.4\n";
    size_t off1 = pdf.size();
    pdf += "1 0 obj\n<< /Type /Catalog /Pages 2 0 R >>\nendobj\n";
    size_t off2 = pdf.size();
    pdf += "2 0 obj\n<< /Type /Pages /Kids [3 0 R] /Count 1 >>\nendobj\n";
    size_t off3 = pdf.size();
    char page_obj[128]{};
    std::snprintf(
        page_obj,
        sizeof(page_obj),
        "3 0 obj\n<< /Type /Page /Parent 2 0 R /MediaBox [0 0 %d %d] >>\nendobj\n",
        w_pt,
        h_pt
    );
    pdf += page_obj;
    size_t xref = pdf.size();
    char tail[256]{};
    std::snprintf(
        tail,
        sizeof(tail),
        "xref\n0 4\n"
        "0000000000 65535 f \n"
        "%010zu 00000 n \n"
        "%010zu 00000 n \n"
        "%010zu 00000 n \n"
        "trailer\n<< /Size 4 /Root 1 0 R >>\nstartxref\n%zu\n%%%%EOF\n",
        off1,
        off2,
        off3,
        xref
    );
    pdf += tail;
    return pdf;
}

std::string build_minimal_valid_pdf() {
    return build_minimal_valid_pdf_sized(595, 842);
}

bool write_file_utf8(const std::string& path_utf8, const void* data, size_t len) {
    const std::wstring wpath = utf8_to_wide_test(path_utf8);
    HANDLE h = CreateFileW(wpath.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    DWORD written = 0;
    BOOL ok = WriteFile(h, data, static_cast<DWORD>(len), &written, nullptr);
    CloseHandle(h);
    return ok && written == len;
}

void test_bmp_unpacker_guards() {
    using namespace swiftnote;
    uint32_t w = 0, h = 0;
    std::vector<uint8_t> bgra;

    // 1. Guard against INT32_MIN height (no signed overflow UB)
    std::vector<uint8_t> bad_min_h(70, 0);
    bad_min_h[0] = 'B';
    bad_min_h[1] = 'M';
    write_u32(bad_min_h, 10, 54);
    write_u32(bad_min_h, 18, 2);
    write_u32(bad_min_h, 22, static_cast<uint32_t>(INT32_MIN));
    write_u16(bad_min_h, 28, 32);
    write_u32(bad_min_h, 30, BI_RGB);
    CHECK(!unpack_win32_bmp_to_bgra(bad_min_h, w, h, bgra), "INT32_MIN height must be rejected");

    // 2. Reject unsupported RLE compression
    std::vector<uint8_t> bad_rle(70, 0);
    bad_rle[0] = 'B';
    bad_rle[1] = 'M';
    write_u32(bad_rle, 10, 54);
    write_u32(bad_rle, 18, 2);
    write_u32(bad_rle, 22, 2);
    write_u16(bad_rle, 28, 32);
    write_u32(bad_rle, 30, BI_RLE8);
    CHECK(!unpack_win32_bmp_to_bgra(bad_rle, w, h, bgra), "BI_RLE8 compression must be rejected");

    // 3. Valid 2x2 top-down 32-bit BGRA BMP
    std::vector<uint8_t> ok_bmp(54 + 16, 0);
    ok_bmp[0] = 'B';
    ok_bmp[1] = 'M';
    write_u32(ok_bmp, 10, 54);
    write_u32(ok_bmp, 18, 2);
    write_u32(ok_bmp, 22, static_cast<uint32_t>(-2)); // top-down
    write_u16(ok_bmp, 28, 32);
    write_u32(ok_bmp, 30, BI_RGB);
    ok_bmp[54] = 0x11;
    ok_bmp[55] = 0x22;
    ok_bmp[56] = 0x33;
    ok_bmp[57] = 0x00;
    CHECK(unpack_win32_bmp_to_bgra(ok_bmp, w, h, bgra), "Valid 32-bit BMP must unpack");
    CHECK(w == 2 && h == 2 && bgra.size() == 16, "Unpacked dimensions must be 2x2");
    CHECK(bgra[0] == 0x11 && bgra[1] == 0x22 && bgra[2] == 0x33 && bgra[3] == 0xFF, "Alpha must be forced opaque");
}

void test_win32_pdf_vietnamese_path_and_errors() {
    using namespace swiftnote;

    wchar_t tmp_dir_w[MAX_PATH]{};
    DWORD n = GetTempPathW(MAX_PATH, tmp_dir_w);
    CHECK(n > 0 && n < MAX_PATH, "GetTempPathW succeeds");

    const std::wstring vi_dir_w = std::wstring(tmp_dir_w, n) + L"SwiftNoteS_Tiếng_Việt_Test";
    CreateDirectoryW(vi_dir_w.c_str(), nullptr);
    const std::string vi_dir_utf8 = wide_to_utf8_test(vi_dir_w);

    // 1. Valid PDF inside a Vietnamese UTF-8 path
    const std::string good_pdf_path = vi_dir_utf8 + "\\Bài giảng Toán học.pdf";
    const std::string pdf_data = build_minimal_valid_pdf();
    CHECK(write_file_utf8(good_pdf_path, pdf_data.data(), pdf_data.size()), "Write valid PDF to Vietnamese path");

    PdfProbeResult probe = probe_win32_pdf_file(good_pdf_path);
    CHECK(probe.error.empty(), "Valid PDF probe must have empty error");
    CHECK(probe.pages.size() == 1, "Valid PDF probe must return 1 page");
    CHECK(probe.pdf_bytes.size() == pdf_data.size(), "Probe must return exact raw PDF bytes");
    if (probe.pages.size() == 1) {
        CHECK(probe.pages[0].width_pt > 590.0 && probe.pages[0].width_pt < 600.0, "Page width ~595pt");
        CHECK(probe.pages[0].height_pt > 838.0 && probe.pages[0].height_pt < 846.0, "Page height ~842pt");
    }

    uint32_t rw = 0, rh = 0;
    std::vector<uint8_t> bgra;
    std::string render_err;
    const bool rendered = render_win32_pdf_page_bgra(
        "test-sha-vi",
        probe.pdf_bytes.data(),
        probe.pdf_bytes.size(),
        0,
        400,
        rw,
        rh,
        bgra,
        &render_err
    );
    CHECK(rendered && rw > 0 && rh > 0 && bgra.size() == static_cast<size_t>(rw) * rh * 4u,
          "WinRT PDF page render must produce BGRA pixels");

    // 2. Corrupt PDF must return clear error string (NEVER silent!)
    const std::string corrupt_pdf_path = vi_dir_utf8 + "\\Hỏng.pdf";
    const char* garbage = "this is definitely not a valid PDF document bytes 1234567890";
    CHECK(write_file_utf8(corrupt_pdf_path, garbage, std::strlen(garbage)), "Write corrupt PDF");
    PdfProbeResult bad_probe = probe_win32_pdf_file(corrupt_pdf_path);
    CHECK(bad_probe.pages.empty(), "Corrupt PDF must yield 0 pages");
    CHECK(!bad_probe.error.empty(), "Corrupt PDF must populate diagnostic error string");

    // 3. Missing file must return clear error string (NEVER silent!)
    PdfProbeResult missing = probe_win32_pdf_file(vi_dir_utf8 + "\\Không tồn tại.pdf");
    CHECK(missing.pages.empty(), "Missing PDF must yield 0 pages");
    CHECK(!missing.error.empty(), "Missing PDF must populate diagnostic error string");

    // Cleanup
    DeleteFileW(utf8_to_wide_test(good_pdf_path).c_str());
    DeleteFileW(utf8_to_wide_test(corrupt_pdf_path).c_str());
    RemoveDirectoryW(vi_dir_w.c_str());
}

void test_app_open_corrupt_pdf_preserves_current_document() {
    using namespace swiftnote;
    PlatformHost host{};
    host.now_ms = []() -> uint64_t { return 1000; };
    host.file_exists = [](const std::string&) { return false; };
    host.remove_file = [](const std::string&) { return true; };
    host.probe_pdf_file = [](const std::string&) {
        PdfProbeResult r{};
        r.error = "PDF is password-protected (0x80070056)";
        return r;
    };

    SwiftNoteApp app(std::move(host));
    SnEngine* eng = app.engine();
    CHECK(eng != nullptr, "SwiftNoteApp creates engine");
    CHECK(sn_doc_add_page(eng) == 1, "Add 2nd page before attempting corrupt PDF open");
    CHECK(sn_doc_page_count(eng) == 2, "Current doc has 2 pages");

    // Attempt to open a failing PDF: MUST NOT wipe the currently open 2-page document!
    app.open_startup_file("C:\\fake\\locked.pdf");
    CHECK(sn_doc_page_count(eng) == 2, "Failed PDF open must preserve existing 2-page document untouched");

    // True 0% idle CPU: when completely idle (no animation, no toast, no autosave pending),
    // next_idle_wait_ms() must return INFINITE (0xFFFFFFFF) for 0 wakeups/sec!
    // Clear the error toast by advancing mock clock past toast duration.
    // (For a brand new idle app with no toast, wait_ms is immediately INFINITE.)
    PlatformHost idle_host{};
    idle_host.now_ms = []() -> uint64_t { return 5000; };
    idle_host.file_exists = [](const std::string&) { return false; };
    idle_host.remove_file = [](const std::string&) { return true; };
    SwiftNoteApp idle_app(std::move(idle_host));
    CHECK(idle_app.next_idle_wait_ms() == 0xFFFFFFFFu, "Idle app must sleep INFINITE for 0% idle CPU");
}

void test_async_pdf_worker_non_blocking() {
    using namespace swiftnote;
    const std::string pdf_data = build_minimal_valid_pdf();
    request_win32_pdf_page_async(
        "async-sha-test",
        reinterpret_cast<const uint8_t*>(pdf_data.data()),
        pdf_data.size(),
        0,
        360,
        nullptr,
        0
    );

    std::vector<PdfAsyncPageResult> results;
    for (int attempt = 0; attempt < 200 && results.empty(); ++attempt) {
        Sleep(10);
        drain_win32_pdf_async_results(results);
    }
    CHECK(results.size() == 1, "Async PDF worker must deliver 1 completed page");
    if (!results.empty()) {
        CHECK(results[0].ok, "Async PDF render must succeed");
        CHECK(results[0].w > 0 && results[0].h > 0, "Async PDF render dimensions must be positive");
        CHECK(results[0].bgra.size() == static_cast<size_t>(results[0].w) * results[0].h * 4u,
              "Async PDF BGRA buffer size must match w*h*4");
    }
}

void test_ffi_abi_layout_contract() {
    CHECK(sn_abi_version() == SN_ABI_VERSION, "Rust sn_abi_version() must match C header SN_ABI_VERSION");

    SnAbiLayout rust{};
    sn_abi_layout(&rust);
    CHECK(rust.abi_version == SN_ABI_VERSION, "SnAbiLayout.abi_version matches header");
    CHECK(rust.struct_count == 25u, "SnAbiLayout covers all 25 repr(C) FFI structs");
    CHECK(rust.sz_rect == sizeof(SnRect), "sizeof(SnRect) matches Rust");
    CHECK(rust.sz_color == sizeof(SnColor), "sizeof(SnColor) matches Rust");
    CHECK(rust.sz_brush_style == sizeof(SnBrushStyle), "sizeof(SnBrushStyle) matches Rust");
    CHECK(rust.sz_input_sample == sizeof(SnInputSample), "sizeof(SnInputSample) matches Rust");
    CHECK(rust.sz_stroke_point == sizeof(SnStrokePoint), "sizeof(SnStrokePoint) matches Rust");
    CHECK(rust.sz_stroke_view == sizeof(SnStrokeView), "sizeof(SnStrokeView) matches Rust");
    CHECK(rust.sz_image_view == sizeof(SnImageView), "sizeof(SnImageView) matches Rust");
    CHECK(rust.sz_shape_edge == sizeof(SnShapeEdge), "sizeof(SnShapeEdge) matches Rust");
    CHECK(rust.sz_shape_view == sizeof(SnShapeView), "sizeof(SnShapeView) matches Rust");
    CHECK(rust.sz_text_view == sizeof(SnTextView), "sizeof(SnTextView) matches Rust");
    CHECK(rust.sz_selection_info == sizeof(SnSelectionInfo), "sizeof(SnSelectionInfo) matches Rust");
    CHECK(rust.sz_page_info == sizeof(SnPageInfo), "sizeof(SnPageInfo) matches Rust");
    CHECK(rust.sz_tool_state == sizeof(SnToolState), "sizeof(SnToolState) matches Rust");
    CHECK(rust.sz_shortcuts == sizeof(SnShortcuts), "sizeof(SnShortcuts) matches Rust");
    CHECK(rust.sz_commit_result == sizeof(SnCommitResult), "sizeof(SnCommitResult) matches Rust");
    CHECK(rust.sz_erase_result == sizeof(SnEraseResult), "sizeof(SnEraseResult) matches Rust");
    CHECK(rust.sz_dirty_result == sizeof(SnDirtyResult), "sizeof(SnDirtyResult) matches Rust");
    CHECK(rust.sz_point_2d == sizeof(SnPoint2D), "sizeof(SnPoint2D) matches Rust");
    CHECK(rust.sz_vault_settings == sizeof(SnVaultSettings), "sizeof(SnVaultSettings) matches Rust");
    CHECK(rust.sz_library_entry == sizeof(SnLibraryEntry), "sizeof(SnLibraryEntry) matches Rust");
    CHECK(rust.sz_outline_item == sizeof(SnOutlineItem), "sizeof(SnOutlineItem) matches Rust");
    CHECK(rust.sz_ink_prefs == sizeof(SnInkPrefs), "sizeof(SnInkPrefs) matches Rust");
    CHECK(rust.sz_search_hit == sizeof(SnSearchHit), "sizeof(SnSearchHit) matches Rust");
    CHECK(rust.sz_audio_clip_info == sizeof(SnAudioClipInfo), "sizeof(SnAudioClipInfo) matches Rust");
    CHECK(rust.sz_ui_prefs == sizeof(SnUiPrefs), "sizeof(SnUiPrefs) matches Rust");
}

void test_app_controller_inking_undo_and_text_idle_cadence() {
    using namespace swiftnote;
    uint64_t mock_clock = 10000;
    PlatformHost host{};
    host.now_ms = [&mock_clock]() -> uint64_t { return mock_clock; };
    host.file_exists = [](const std::string&) { return false; };
    host.remove_file = [](const std::string&) { return true; };

    SwiftNoteApp app(std::move(host));
    app.on_resize(1280.0f, 800.0f);
    CHECK(app.next_idle_wait_ms() == 0xFFFFFFFFu, "Freshly resized idle app must sleep INFINITE");

    // 1. Simulate a 240Hz-style stylus stroke across the canvas
    PointerPacket p0{};
    p0.pointer_id = 7;
    p0.device = PointerDevice::Pen;
    p0.screen_x = 520.0f;
    p0.screen_y = 260.0f;
    p0.pressure = 0.55f;
    p0.timestamp_ms = mock_clock;
    app.on_pointer_down(p0);
    CHECK(app.is_active_inking(), "Stylus down on canvas must enter active inking");

    std::vector<PointerPacket> batch;
    for (int i = 1; i <= 6; ++i) {
        mock_clock += 4;
        PointerPacket pt = p0;
        pt.screen_x = 520.0f + static_cast<float>(i) * 18.0f;
        pt.screen_y = 260.0f + static_cast<float>(i) * 9.0f;
        pt.pressure = 0.6f;
        pt.timestamp_ms = mock_clock;
        batch.push_back(pt);
    }
    app.on_pointer_move_batch(batch.data(), batch.size());

    mock_clock += 4;
    PointerPacket p_up = batch.back();
    p_up.timestamp_ms = mock_clock;
    app.on_pointer_up(p_up);
    CHECK(!app.is_active_inking(), "Stylus up must finish active inking");

    SnPageInfo pinfo{};
    CHECK(sn_doc_get_page_info(app.engine(), 0, &pinfo), "Page 0 info available");
    CHECK(pinfo.stroke_count == 1u, "Stylus stroke committed to page 0");

    SnToolState ts{};
    sn_tool_get_state(app.engine(), &ts);
    CHECK(ts.dirty && ts.can_undo, "Committed stroke marks doc dirty and undoable");

    // 2. Undo (Ctrl+Z) & Redo (Ctrl+Y)
    app.on_key_down('Z', true, false, false);
    CHECK(sn_doc_get_page_info(app.engine(), 0, &pinfo) && pinfo.stroke_count == 0u,
          "Ctrl+Z must undo committed stroke");
    sn_tool_get_state(app.engine(), &ts);
    CHECK(ts.can_redo, "Undo enables redo");

    app.on_key_down('Y', true, false, false);
    CHECK(sn_doc_get_page_info(app.engine(), 0, &pinfo) && pinfo.stroke_count == 1u,
          "Ctrl+Y must redo committed stroke");

    // 3. TextBox edit mode: Vietnamese UTF-32 input + low-power caret blink cadence
    sn_tool_set_active(app.engine(), SN_TOOL_TEXT);
    PointerPacket tclick{};
    tclick.pointer_id = 1;
    tclick.device = PointerDevice::Mouse;
    tclick.screen_x = 640.0f;
    tclick.screen_y = 320.0f;
    tclick.timestamp_ms = mock_clock + 20;
    app.on_pointer_down(tclick);
    app.on_pointer_up(tclick);
    CHECK(app.is_editing_text(), "Clicking canvas with Text tool enters text editing");
    const uint32_t text_wait = app.next_idle_wait_ms();
    CHECK(text_wait > 16u && text_wait <= 530u,
          "Text edit mode must use low-power caret blink cadence (not 60Hz busy spin)");

    app.on_text_char(0x0110u); // 'Đ'
    app.on_text_char(0x1EC1u); // 'ề'
    app.on_key_down(VK_ESCAPE, false, false, false);
    CHECK(!app.is_editing_text(), "Escape exits text edit mode cleanly");

    app.flush_autosave_now(true);
}

void test_win32_diagnostics_rotation_and_logging() {
    using namespace swiftnote;
    wchar_t tmp_dir_w[MAX_PATH]{};
    const DWORD n = GetTempPathW(MAX_PATH, tmp_dir_w);
    CHECK(n > 0 && n < MAX_PATH, "GetTempPathW succeeds for diagnostics test");

    const std::wstring base_dir = std::wstring(tmp_dir_w, n) + L"SwiftNoteS_Nhật_Ký_Test";
    const std::wstring logs_dir = base_dir + L"\\logs";
    const std::wstring crashes_dir = base_dir + L"\\crashes";

    // Clean any leftover files from an earlier interrupted run
    DeleteFileW((logs_dir + L"\\swiftnote.log").c_str());
    DeleteFileW((logs_dir + L"\\swiftnote.1.log").c_str());
    DeleteFileW((logs_dir + L"\\swiftnote.2.log").c_str());
    DeleteFileW((logs_dir + L"\\swiftnote.3.log").c_str());

    init_win32_diagnostics(base_dir, 384ull, false);
    CHECK(!get_win32_log_path().empty(), "Diagnostics log path initialized");

    for (int i = 0; i < 14; ++i) {
        log_win32_diag(
            (i % 2 == 0) ? DiagLevel::Info : DiagLevel::Error,
            "DIAG_TEST",
            "Bản ghi kiểm thử tiếng Việt #" + std::to_string(i) + " — Swift Note S rotation check"
        );
    }
    shutdown_win32_diagnostics();

    const auto file_exists_w = [](const std::wstring& p) {
        const DWORD a = GetFileAttributesW(p.c_str());
        return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY) == 0;
    };

    const std::wstring log0 = logs_dir + L"\\swiftnote.log";
    const std::wstring log1 = logs_dir + L"\\swiftnote.1.log";
    const std::wstring log2 = logs_dir + L"\\swiftnote.2.log";
    const std::wstring log3 = logs_dir + L"\\swiftnote.3.log";

    CHECK(file_exists_w(log0), "Active swiftnote.log must exist");
    CHECK(file_exists_w(log1), "Rotated swiftnote.1.log must exist");
    CHECK(file_exists_w(log2), "Rotated swiftnote.2.log must exist");
    CHECK(!file_exists_w(log3), "Rotation must stay bounded (no swiftnote.3.log)");

    // Read active log and verify UTF-8 Vietnamese payload + subsystem tag
    HANDLE h = CreateFileW(log0.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    CHECK(h != INVALID_HANDLE_VALUE, "Open active swiftnote.log for verification");
    if (h != INVALID_HANDLE_VALUE) {
        std::string content(4096, '\0');
        DWORD read = 0;
        if (ReadFile(h, content.data(), static_cast<DWORD>(content.size()), &read, nullptr)) {
            content.resize(read);
        } else {
            content.clear();
        }
        CloseHandle(h);
        CHECK(content.find("[DIAG_TEST]") != std::string::npos, "Log line includes subsystem tag");
        CHECK(content.find("tiếng Việt") != std::string::npos, "Log line preserves UTF-8 Vietnamese text");
    }

    DeleteFileW(log0.c_str());
    DeleteFileW(log1.c_str());
    DeleteFileW(log2.c_str());
    RemoveDirectoryW(logs_dir.c_str());
    RemoveDirectoryW(crashes_dir.c_str());
    RemoveDirectoryW(base_dir.c_str());
}

void test_unsaved_changes_guard_modal() {
    using namespace swiftnote;
    wchar_t tmp_dir_w[MAX_PATH]{};
    const DWORD n = GetTempPathW(MAX_PATH, tmp_dir_w);
    CHECK(n > 0 && n < MAX_PATH, "GetTempPathW succeeds for unsaved modal test");
    std::string tmp_dir;
    {
        const int len = WideCharToMultiByte(CP_UTF8, 0, tmp_dir_w, static_cast<int>(n), nullptr, 0, nullptr, nullptr);
        tmp_dir.resize(static_cast<size_t>(len));
        WideCharToMultiByte(CP_UTF8, 0, tmp_dir_w, static_cast<int>(n), tmp_dir.data(), len, nullptr, nullptr);
    }

    const std::string saved_old = tmp_dir + "swiftnote_unsaved_old.swnote";
    const std::string target_other = tmp_dir + "swiftnote_unsaved_target.swnote";
    DeleteFileA(saved_old.c_str());
    DeleteFileA(target_other.c_str());

    // Prepare a valid 2-page target .swnote on disk
    {
        SnEngine* prep = sn_engine_new();
        sn_doc_set_title(prep, "TargetBook");
        sn_doc_add_page(prep);
        CHECK(sn_doc_save_swnote(prep, target_other.c_str()), "Save target .swnote fixture");
        sn_engine_free(prep);
    }

    std::string next_save_dialog_result;
    PlatformHost host{};
    host.now_ms = []() -> uint64_t { return 2000; };
    host.file_exists = [](const std::string&) { return false; };
    host.remove_file = [](const std::string&) { return true; };
    host.show_save_file_dialog = [&](const std::string&, SaveFileKind) -> std::string {
        return next_save_dialog_result;
    };

    SwiftNoteApp app(std::move(host));
    app.on_resize(1280.0f, 800.0f);

    // 1. Clean untitled doc opens another file immediately (no modal)
    CHECK(!app.has_unsaved_changes(), "Fresh note has no unsaved changes");
    app.open_startup_file(target_other);
    CHECK(!app.is_unsaved_modal_open(), "Clean note opens target file without prompt");
    CHECK(sn_doc_page_count(app.engine()) == 2u, "Target 2-page .swnote loaded");

    // 2. Switch to fresh untitled note (clean) and add unsaved work
    app.on_key_down('N', true, false, false);
    CHECK(!app.is_unsaved_modal_open(), "Clean .swnote creates new note without prompt");
    CHECK(sn_doc_page_count(app.engine()) == 1u, "Fresh untitled note has 1 page");
    sn_doc_set_title(app.engine(), "MyDraft");
    CHECK(app.has_unsaved_changes(), "Edited untitled note reports unsaved changes");

    // 3. Attempt to open target_other -> UnsavedModal MUST open and preserve MyDraft!
    app.open_startup_file(target_other);
    CHECK(app.is_unsaved_modal_open(), "Opening another file with unsaved draft shows UnsavedModal");
    CHECK(sn_doc_page_count(app.engine()) == 1u, "Current unsaved note preserved while modal is open");

    // 4. Pressing Escape cancels cleanly
    app.on_key_down(VK_ESCAPE, false, false, false);
    CHECK(!app.is_unsaved_modal_open(), "Escape closes UnsavedModal");
    CHECK(sn_doc_page_count(app.engine()) == 1u, "Original unsaved note still open after Cancel");

    // 5. Try again + press Enter (Save), but user cancels Save File dialog -> stays safely on MyDraft!
    next_save_dialog_result.clear();
    app.open_startup_file(target_other);
    CHECK(app.is_unsaved_modal_open(), "UnsavedModal opens again");
    app.on_key_down(VK_RETURN, false, false, false);
    CHECK(!app.is_unsaved_modal_open(), "Cancelling Save dialog closes modal");
    CHECK(sn_doc_page_count(app.engine()) == 1u, "Cancelling Save dialog keeps original note untouched");

    // 6. Try again + press Enter (Save) with valid path -> saves MyDraft to disk AND opens target_other!
    next_save_dialog_result = saved_old;
    app.open_startup_file(target_other);
    CHECK(app.is_unsaved_modal_open(), "UnsavedModal opens before Save+Switch");
    app.on_key_down(VK_RETURN, false, false, false);
    CHECK(!app.is_unsaved_modal_open(), "Modal closes after Save+Switch");
    CHECK(sn_doc_page_count(app.engine()) == 2u, "Target 2-page .swnote opened automatically after saving old note");
    CHECK(GetFileAttributesA(saved_old.c_str()) != INVALID_FILE_ATTRIBUTES, "Old unsaved note was written to .swnote on disk");

    DeleteFileA(saved_old.c_str());
    DeleteFileA(target_other.c_str());
}

void test_close_guard_and_drag_drop() {
    char tmp_dir[MAX_PATH]{};
    GetTempPathA(MAX_PATH, tmp_dir);
    const std::string saved_close = std::string(tmp_dir) + "swiftnote_close_guard_test.swnote";
    DeleteFileA(saved_close.c_str());

    bool close_requested = false;
    swiftnote::PlatformHost host{};
    host.now_ms = []() -> uint64_t { return 2000; };
    host.show_save_file_dialog = [&](const std::string&, swiftnote::SaveFileKind) { return saved_close; };
    host.request_close_window = [&]() { close_requested = true; };
    host.load_image_file = [](const std::string&) {
        swiftnote::ClipboardImageData img{};
        img.is_png = false;
        img.width = 2;
        img.height = 2;
        img.bytes = {
            255, 0, 0, 255,   0, 255, 0, 255,
            0, 0, 255, 255,   255, 255, 255, 255,
        };
        return img;
    };

    swiftnote::SwiftNoteApp app(std::move(host));
    app.on_resize(1280.0f, 800.0f);

    // 1. Drag & Drop an image onto the canvas inserts it onto page 0
    const size_t before_imgs = sn_page_image_count(app.engine(), 0);
    app.on_files_dropped({"C:\\fake\\diagram.jpg"}, 640.0f, 400.0f);
    CHECK(sn_page_image_count(app.engine(), 0) == before_imgs + 1u, "Drag & Drop image inserts ImageEntity onto page 0");

    // 2. Disable Auto-Save -> closing window must block and open UnsavedModal
    sn_settings_set_auto_save(app.engine(), false);
    CHECK(!app.on_window_close_requested(), "Closing window with Auto-Save OFF and unsaved changes opens UnsavedModal");
    CHECK(app.is_unsaved_modal_open(), "UnsavedModal is open on window close");
    CHECK(!close_requested, "Window close callback not fired before user confirms");

    // 3. Pressing Enter saves the note and triggers request_close_window, then allows close
    app.on_key_down(VK_RETURN, false, false, false);
    CHECK(close_requested, "Confirming Save in close UnsavedModal triggers request_close_window");
    CHECK(app.on_window_close_requested(), "Subsequent close check passes immediately after Save");
    CHECK(GetFileAttributesA(saved_close.c_str()) != INVALID_FILE_ATTRIBUTES, "Saved .swnote exists on disk after close Save");

    DeleteFileA(saved_close.c_str());
}

void test_multitab_print_and_accessibility() {
    using namespace swiftnote;
    char tmp_dir[MAX_PATH]{};
    GetTempPathA(MAX_PATH, tmp_dir);
    const std::string draft_probe = std::string(tmp_dir) + "swiftnote_v096_draft.swnote";

    bool new_window_called = false;
    bool print_called = false;
    bool print_pdf_existed_during_call = false;
    std::string printed_pdf_path;
    std::vector<std::string> a11y_msgs;

    PlatformHost host{};
    host.now_ms = []() -> uint64_t { return 55000; };
    host.get_draft_path = [&]() { return draft_probe; };
    host.file_exists = [](const std::string&) { return false; };
    host.remove_file = [](const std::string& p) { return DeleteFileA(p.c_str()) != 0; };
    host.open_new_window = [&](const std::string&) {
        new_window_called = true;
        return true;
    };
    host.print_pdf_file = [&](const std::string& pdf_path, const std::string&) {
        print_called = true;
        printed_pdf_path = pdf_path;
        print_pdf_existed_during_call = (GetFileAttributesA(pdf_path.c_str()) != INVALID_FILE_ATTRIBUTES);
        return true;
    };
    host.announce_a11y = [&](const std::string& msg) { a11y_msgs.push_back(msg); };

    SwiftNoteApp app(std::move(host));
    app.on_resize(1280.0f, 800.0f);

    // 1. Multi-tab lifecycle: Ctrl+T creates tab 2, Ctrl+Tab switches, Ctrl+W closes clean tab
    CHECK(app.tab_count() == 1u && app.active_tab_index() == 0u, "Starts with 1 active tab");
    app.on_key_down('T', true, false, false);
    CHECK(app.tab_count() == 2u && app.active_tab_index() == 1u, "Ctrl+T opens second tab");
    sn_doc_set_title(app.engine(), "TabTwoDirty");
    CHECK(app.has_unsaved_changes(), "Tab 2 becomes dirty after edit");

    app.on_key_down(VK_TAB, true, false, false);
    CHECK(app.active_tab_index() == 0u, "Ctrl+Tab cycles back to tab 0");
    CHECK(!app.has_unsaved_changes(), "Tab 0 remains independent and clean");

    // 2. Closing dirty tab 1 triggers UnsavedModal
    app.action_close_tab(1);
    CHECK(app.active_tab_index() == 1u && app.is_unsaved_modal_open(), "Closing dirty tab shows UnsavedModal");
    app.on_key_down(VK_ESCAPE, false, false, false);
    CHECK(!app.is_unsaved_modal_open() && app.tab_count() == 2u, "Escape cancels closing dirty tab");

    // 3. Direct OS Printing (Ctrl+P) exports clean temporary PDF, invokes host print, and removes temp file
    app.on_key_down('P', true, false, false);
    CHECK(print_called, "Ctrl+P triggers PlatformHost::print_pdf_file");
    CHECK(print_pdf_existed_during_call, "Temporary print PDF exists on disk during print callback");
    CHECK(GetFileAttributesA(printed_pdf_path.c_str()) == INVALID_FILE_ATTRIBUTES, "Temporary print PDF cleaned up after print");

    // 4. Multi-Window launch (Ctrl+Shift+N)
    app.on_key_down('N', true, true, false);
    CHECK(new_window_called, "Ctrl+Shift+N invokes PlatformHost::open_new_window");

    // 5. Accessibility: High Contrast, Reduced Motion, UI Scale, F6 keyboard focus & multi-tab prefs sync
    SnUiPrefs up{};
    up.high_contrast = true;
    up.reduced_motion = true;
    up.ui_scale = 1.25f;
    up.linux_renderer_pref = SN_LINUX_RENDERER_GPU_VULKAN;
    app.set_ui_prefs(up);
    CHECK(app.ui_prefs().high_contrast && app.ui_prefs().reduced_motion, "UI prefs updated on active tab");
    app.action_switch_tab(0);
    CHECK(app.ui_prefs().high_contrast && app.ui_prefs().reduced_motion, "UI prefs propagated cleanly to tab 0");

    const UiTheme hc_light = make_ui_theme(false, true);
    const UiTheme std_light = make_ui_theme(false, false);
    CHECK(hc_light.text_primary.r == 0.0f && hc_light.bar_border.r < std_light.bar_border.r, "High Contrast strengthens light theme contrast");

    CHECK(!app.is_keyboard_focus_active(), "Keyboard focus initially inactive");
    app.on_key_down(VK_F6, false, false, false);
    CHECK(app.is_keyboard_focus_active(), "F6 activates keyboard toolbar focus ring");
    app.on_key_down(VK_ESCAPE, false, false, false);
    CHECK(!app.is_keyboard_focus_active(), "Escape returns keyboard focus to canvas");
    CHECK(!a11y_msgs.empty(), "Screen-reader announcements emitted via PlatformHost::announce_a11y");

    // 6. Shape Tool: after dragging a shape (selected), clicking outside its hitbox deselects (Esc)
    //    WITHOUT creating a second shape on that click!
    sn_tool_set_active(app.engine(), SN_TOOL_SHAPE);
    CHECK(sn_page_shape_count(app.engine(), 0) == 0u, "Page 0 initially has 0 shapes");
    PointerPacket sp{};
    sp.pointer_id = 42;
    sp.device = PointerDevice::Mouse;
    sp.left_button = true;
    sp.screen_x = 460.0f;
    sp.screen_y = 260.0f;
    sp.timestamp_ms = 56000;
    app.on_pointer_down(sp);
    sp.screen_x = 580.0f;
    sp.screen_y = 360.0f;
    sp.timestamp_ms = 56020;
    app.on_pointer_move_batch(&sp, 1);
    app.on_pointer_up(sp);
    CHECK(sn_page_shape_count(app.engine(), 0) == 1u, "Dragging in Shape tool creates 1 shape");
    SnSelectionInfo s_after{};
    CHECK(sn_selection_get_info(app.engine(), &s_after) && s_after.single_kind == SN_SEL_SHAPE,
          "Newly created shape is selected");

    // Click far outside the selected shape's hitbox -> must deselect ONLY (like Esc), NOT draw a 2nd shape!
    sp.screen_x = 760.0f;
    sp.screen_y = 540.0f;
    sp.timestamp_ms = 56100;
    app.on_pointer_down(sp);
    sp.screen_x = 840.0f;
    sp.screen_y = 620.0f;
    sp.timestamp_ms = 56120;
    app.on_pointer_move_batch(&sp, 1);
    app.on_pointer_up(sp);
    SnSelectionInfo s_cleared{};
    CHECK(!sn_selection_get_info(app.engine(), &s_cleared),
          "Clicking outside selected shape hitbox exits selection (Esc behavior)");
    CHECK(sn_page_shape_count(app.engine(), 0) == 1u,
          "Clicking outside selected shape does NOT create a new shape on that click");

    // Now that nothing is selected, dragging creates a 2nd shape normally!
    sp.screen_x = 760.0f;
    sp.screen_y = 540.0f;
    sp.timestamp_ms = 56200;
    app.on_pointer_down(sp);
    sp.screen_x = 860.0f;
    sp.screen_y = 630.0f;
    sp.timestamp_ms = 56220;
    app.on_pointer_move_batch(&sp, 1);
    app.on_pointer_up(sp);
    CHECK(sn_page_shape_count(app.engine(), 0) == 2u,
          "Subsequent drag when deselected creates a 2nd shape");
}

void test_win32_pdf_hd_crop_and_proportional_clamping() {
    using namespace swiftnote;

    // 1. Proportional clamping on ultra-tall page (300 x 1200 pt, 1:4 aspect) at target_w = 1600
    const std::string tall_pdf = build_minimal_valid_pdf_sized(300, 1200);
    uint32_t tw = 0, th = 0;
    std::vector<uint8_t> bgra;
    std::string err;
    const bool tall_ok = render_win32_pdf_page_bgra(
        "tall-clamp-sha",
        reinterpret_cast<const uint8_t*>(tall_pdf.data()),
        tall_pdf.size(),
        0,
        1600,
        tw,
        th,
        bgra,
        &err
    );
    CHECK(tall_ok && tw > 0 && th > 0, "Ultra-tall PDF full-page render must succeed");
    if (tall_ok && tw > 0) {
        CHECK(th <= 2560u, "Ultra-tall PDF height must stay within lean 2560px base cap");
        CHECK(static_cast<uint64_t>(tw) * static_cast<uint64_t>(th) <= 3'650'000ULL,
              "Full-page base render must stay within 3.6M px (~14.4 MB) RAM cap");
        const double aspect = static_cast<double>(th) / static_cast<double>(tw);
        CHECK(aspect > 3.92 && aspect < 4.08, "Proportional clamp must preserve 1:4 aspect ratio without distortion");
    }

    // 2. High-zoom SourceRect detail crop:
    //    2a) Realistic 16:9 viewport crop (25% x 15% of A4 at 8400px -> exact ~2100 x ~1782 px, 1:1 native!)
    const std::string a4_pdf = build_minimal_valid_pdf();
    uint32_t cw = 0, ch = 0;
    bgra.clear();
    err.clear();
    const PdfSourceCrop viewport_crop{0.25, 0.25, 0.50, 0.40};
    const bool crop_ok = render_win32_pdf_page_crop_bgra(
        "hd-crop-sha",
        reinterpret_cast<const uint8_t*>(a4_pdf.data()),
        a4_pdf.size(),
        0,
        8400,
        viewport_crop,
        cw,
        ch,
        bgra,
        &err
    );
    CHECK(crop_ok, "High-zoom 8400px SourceRect viewport crop must succeed");
    CHECK(cw >= 2080u && cw <= 2120u, "Viewport crop at 8400px effective width must yield exact ~2100px width");
    CHECK(ch >= 1760u && ch <= 1805u, "Viewport crop at 8400px effective width must preserve exact height (~1782px)");
    CHECK(bgra.size() == static_cast<size_t>(cw) * static_cast<size_t>(ch) * 4u,
          "HD crop BGRA size must match w*h*4");

    //    2b) Oversized detail crop (25% x 25% at 8400px) must honor strict 5.2M px (~20.8 MB) ceiling!
    uint32_t ow = 0, oh = 0;
    bgra.clear();
    const bool cap_ok = render_win32_pdf_page_crop_bgra(
        "hd-crop-sha",
        reinterpret_cast<const uint8_t*>(a4_pdf.data()),
        a4_pdf.size(),
        0,
        8400,
        PdfSourceCrop{0.25, 0.25, 0.50, 0.50},
        ow,
        oh,
        bgra,
        &err
    );
    CHECK(cap_ok && ow > 0 && oh > 0, "Oversized HD detail crop must clamp cleanly");
    CHECK(static_cast<uint64_t>(ow) * static_cast<uint64_t>(oh) <= 5'250'000ULL,
          "HD detail crop must stay strictly within 5.2M px (~20.8 MB) RAM ceiling");
    if (ow > 0) {
        const double crop_aspect = static_cast<double>(oh) / static_cast<double>(ow);
        CHECK(crop_aspect > 1.39 && crop_aspect < 1.44, "Detail pixel cap must preserve exact A4 aspect ratio");
    }

    // 3. Edge & inverted crop safety sanitization
    const PdfSourceCrop edge_crop = PdfSourceCrop{0.995, 0.995, 1.0, 1.0}.sanitized();
    CHECK(edge_crop.u0 >= 0.0 && edge_crop.u1 <= 1.0 && (edge_crop.u1 - edge_crop.u0) >= 0.009,
          "Edge crop must sanitize to valid non-empty span");
    const PdfSourceCrop inverted = PdfSourceCrop{0.6, 0.7, 0.3, 0.2}.sanitized();
    CHECK(inverted.u0 < inverted.u1 && inverted.v0 < inverted.v1,
          "Inverted crop must sanitize to ordered bounds");
    uint32_t ew = 0, eh = 0;
    bgra.clear();
    const bool edge_ok = render_win32_pdf_page_crop_bgra(
        "hd-crop-sha",
        reinterpret_cast<const uint8_t*>(a4_pdf.data()),
        a4_pdf.size(),
        0,
        4800,
        PdfSourceCrop{0.995, 0.995, 1.0, 1.0},
        ew,
        eh,
        bgra,
        &err
    );
    CHECK(edge_ok && ew >= 40u && eh >= 40u, "Near-edge crop must clamp cleanly and render without error");

    // 4. Async HD Detail Crop with Latest-Wins coalescing
    std::vector<PdfAsyncPageResult> drained;
    drain_win32_pdf_async_results(drained);
    drained.clear();

    const uint8_t* ptr = reinterpret_cast<const uint8_t*>(a4_pdf.data());
    request_win32_pdf_page_crop_async("coalesce-sha", ptr, a4_pdf.size(), 0, 3600, {0.0, 0.0, 0.5, 0.5}, nullptr, 0);
    request_win32_pdf_page_crop_async("coalesce-sha", ptr, a4_pdf.size(), 0, 4800, {0.1, 0.1, 0.6, 0.6}, nullptr, 0);
    request_win32_pdf_page_crop_async("coalesce-sha", ptr, a4_pdf.size(), 0, 6400, {0.2, 0.2, 0.5, 0.5}, nullptr, 0);

    std::vector<PdfAsyncPageResult> all_results;
    for (int attempt = 0; attempt < 250; ++attempt) {
        Sleep(15);
        std::vector<PdfAsyncPageResult> batch;
        drain_win32_pdf_async_results(batch);
        for (auto& r : batch) {
            all_results.push_back(std::move(r));
        }
        bool saw_latest = false;
        for (const auto& r : all_results) {
            if (r.is_detail && r.effective_page_w == 6400u) saw_latest = true;
        }
        if (saw_latest) break;
    }
    CHECK(!all_results.empty(), "Async HD detail worker must deliver results");
    CHECK(all_results.size() <= 2u, "Latest-Wins coalescing must drop intermediate superseded detail jobs");
    if (!all_results.empty()) {
        const auto& last = all_results.back();
        CHECK(last.ok && last.is_detail, "Latest coalesced HD detail job must succeed and be flagged is_detail");
        CHECK(last.effective_page_w == 6400u, "Latest coalesced job must match newest requested effective_page_w");
        CHECK(last.w >= 1880u && last.w <= 1960u, "Latest coalesced crop width must match 0.3 * 6400 (~1920px)");
    }
}

void test_smooth_wheel_and_stutter_resilient_pan_physics() {
    using namespace swiftnote;
    uint64_t mock_clock = 50000;
    PlatformHost host{};
    host.now_ms = [&mock_clock]() -> uint64_t { return mock_clock; };
    host.file_exists = [](const std::string&) { return false; };
    host.remove_file = [](const std::string&) { return true; };

    SwiftNoteApp app(std::move(host));
    app.on_resize(1280.0f, 800.0f);
    // Add pages so there is plenty of vertical scroll room
    sn_doc_add_page(app.engine());
    sn_doc_add_page(app.engine());
    sn_doc_add_page(app.engine());

    // 1. Mouse wheel scroll: immediate frame-1 motion (zero pause) & monotonic deceleration (zero lurch)
    const double y0 = app.camera().scroll_y;
    const double expected_delta = 102.0 / app.camera().zoom;
    app.on_mouse_wheel(640.0f, 400.0f, -1.0f, false, false);
    CHECK(app.needs_continuous_animation(), "Wheel scroll must activate smooth glide animation");

    // Wake from idle on frame 1
    mock_clock += 16;
    app.tick_animations(mock_clock);
    const double y1 = app.camera().scroll_y;
    const double step1 = y1 - y0;
    CHECK(step1 > expected_delta * 0.12,
          "Wheel frame 1 must respond immediately (>= 12% of step) with zero initial hesitation");

    // Step at steady 60Hz (16ms) and verify monotonic ease-out (no post-pause acceleration spike)
    double prev_step = step1;
    double prev_y = y1;
    bool monotonic_ease_out = true;
    for (int f = 0; f < 35; ++f) {
        mock_clock += 16;
        app.tick_animations(mock_clock);
        const double cur_y = app.camera().scroll_y;
        const double cur_step = cur_y - prev_y;
        // Allow <= 0.25 DIP tolerance for the final sub-pixel settle snap
        if (cur_step > prev_step + 0.25) {
            monotonic_ease_out = false;
        }
        CHECK(cur_y <= y0 + expected_delta + 0.5, "Wheel glide must never overshoot target");
        prev_step = cur_step;
        prev_y = cur_y;
    }
    CHECK(monotonic_ease_out, "Wheel glide must decelerate monotonically without acceleration spikes");
    CHECK(!app.needs_continuous_animation(), "Wheel glide must settle cleanly back to idle");

    // 2. Mouse/Pen panning with stutter + burst packets: VSync-locked & bounded release velocity
    mock_clock += 500;
    const double pan_start_y = app.camera().scroll_y;
    PointerPacket p_down{};
    p_down.pointer_id = 11;
    p_down.device = PointerDevice::Pen;
    p_down.screen_x = 12.0f; // side margin -> background pan
    p_down.screen_y = 600.0f;
    p_down.timestamp_ms = mock_clock;
    app.on_pointer_down(p_down);
    CHECK(!app.is_active_inking(), "Panning must NOT disable VSync via is_active_inking()");

    // Steady drag upward (scrolling down) at ~400 DIP/s over 48ms (3 steps of 16ms, 6.4px each)
    float cur_sy = 600.0f;
    for (int i = 0; i < 3; ++i) {
        mock_clock += 16;
        cur_sy -= 6.4f;
        PointerPacket mv = p_down;
        mv.screen_y = cur_sy;
        mv.timestamp_ms = mock_clock;
        app.on_pointer_move_batch(&mv, 1);
    }
    // Simulate a 32ms stutter followed by a 1ms burst of accumulated displacement (12.8px)
    mock_clock += 32;
    cur_sy -= 12.8f;
    PointerPacket mv_burst = p_down;
    mv_burst.screen_y = cur_sy;
    mv_burst.timestamp_ms = mock_clock;
    app.on_pointer_move_batch(&mv_burst, 1);

    // Release 2ms later
    mock_clock += 2;
    PointerPacket p_up = mv_burst;
    p_up.timestamp_ms = mock_clock;
    app.on_pointer_up(p_up);

    const double y_at_release = app.camera().scroll_y;
    CHECK(y_at_release > pan_start_y + 10.0, "Panning drag must move camera smoothly");

    // Measure first inertia frame speed (16ms): true hand speed was ~400 DIP/s, so canvas step in 16ms
    // should be around ~6.4 / zoom, NOT spiked 4x-8x by the 1ms/4ms burst!
    mock_clock += 16;
    app.tick_animations(mock_clock);
    const double inertia_step1_screen = (app.camera().scroll_y - y_at_release) * app.camera().zoom;
    CHECK(inertia_step1_screen > 2.0 && inertia_step1_screen < 12.0,
          "Post-stutter pan inertia must reflect true ~400 DIP/s hand speed without velocity spike");

    // Let inertia coast to a clean stop
    for (int f = 0; f < 90; ++f) {
        mock_clock += 16;
        app.tick_animations(mock_clock);
    }
    CHECK(!app.needs_continuous_animation(), "Pan kinetic inertia must decay cleanly back to idle");

    // 3. Deliberate pan followed by a brief pause (>60ms) before release -> zero drift
    mock_clock += 200;
    PointerPacket p2 = p_down;
    p2.screen_y = 500.0f;
    p2.timestamp_ms = mock_clock;
    app.on_pointer_down(p2);
    mock_clock += 16;
    p2.screen_y = 450.0f;
    p2.timestamp_ms = mock_clock;
    app.on_pointer_move_batch(&p2, 1);
    // Hold still for 80ms before lifting
    mock_clock += 80;
    p2.timestamp_ms = mock_clock;
    app.on_pointer_up(p2);
    CHECK(!app.needs_continuous_animation(), "Pausing >55ms before lifting pan must stop dead with zero drift");
}

void test_image_import_paste_viewport_center_and_pen_bg_pan_keeps_selection() {
    using namespace swiftnote;
    uint64_t mock_clock = 90000;
    bool open_img_called = false;

    auto make_rgba_image = [](uint32_t w, uint32_t h) {
        ClipboardImageData img{};
        img.is_png = false;
        img.width = w;
        img.height = h;
        img.bytes.assign(static_cast<size_t>(w) * h * 4u, 255u);
        return img;
    };

    PlatformHost host{};
    host.now_ms = [&mock_clock]() -> uint64_t { return mock_clock; };
    host.file_exists = [](const std::string&) { return false; };
    host.remove_file = [](const std::string&) { return true; };
    host.show_open_image_dialog = [&open_img_called]() -> std::string {
        open_img_called = true;
        return "mock_diagram.png";
    };
    host.load_image_file = [&](const std::string&) { return make_rgba_image(120, 80); };
    host.read_clipboard_image = [&]() { return make_rgba_image(100, 60); };

    SwiftNoteApp app(std::move(host));
    app.on_resize(1280.0f, 800.0f);
    sn_doc_add_page(app.engine());
    sn_doc_add_page(app.engine());

    // Scroll onto Page 1 (2nd page) around its vertical middle so double-subtraction bugs would fail loudly
    SnPageInfo p1{};
    CHECK(sn_doc_get_page_info(app.engine(), 1, &p1), "Page 1 info available");
    // Use wheel notches to scroll down well into Page 1
    for (int i = 0; i < 16; ++i) {
        app.on_mouse_wheel(640.0f, 400.0f, -1.0f, false, false);
        mock_clock += 16;
        app.tick_animations(mock_clock);
    }
    for (int f = 0; f < 40; ++f) {
        mock_clock += 16;
        app.tick_animations(mock_clock);
    }

    // Compute expected viewport center in canvas space
    const double view_cx_before = app.camera().scroll_x;
    const double view_cy_before = app.camera().scroll_y + (800.0 - 52.0) * 0.5 / app.camera().zoom;
    const int32_t expected_pidx = sn_doc_page_index_at_y(app.engine(), view_cy_before);
    CHECK(expected_pidx >= 1, "Viewport must be scrolled onto Page 1 or later");

    // 1. Import image from file via Ctrl+Shift+I
    app.on_key_down('I', true, true, false);
    CHECK(open_img_called, "Ctrl+Shift+I must invoke show_open_image_dialog");

    SnToolState ts{};
    sn_tool_get_state(app.engine(), &ts);
    CHECK(ts.active_tool == SN_TOOL_SELECT, "Importing image must activate Select mode");

    SnSelectionInfo si{};
    CHECK(sn_selection_get_info(app.engine(), &si) && si.active && si.image_count == 1u && si.single_kind == SN_SEL_IMAGE,
          "Imported image must be selected immediately");
    int32_t sel_pidx = -1;
    SnImageView iv{};
    CHECK(sn_image_get_selected(app.engine(), &sel_pidx, &iv) && sel_pidx == expected_pidx,
          "Imported image must be placed on the currently visible page");

    SnPageInfo sel_page{};
    CHECK(sn_doc_get_page_info(app.engine(), static_cast<size_t>(sel_pidx), &sel_page), "Selected page info");
    const double img_cx_canvas = -sel_page.width * 0.5 + iv.x + iv.width * 0.5;
    const double img_cy_canvas = sel_page.offset_y + iv.y + iv.height * 0.5;
    CHECK(std::abs(img_cx_canvas - view_cx_before) < 25.0,
          "Imported image X center must match current visible viewport center");
    CHECK(std::abs(img_cy_canvas - view_cy_before) < 60.0,
          "Imported image Y center must match current visible viewport center (not clamped to page top)");

    // 2. Pen background pan while 1 object is selected -> must scroll WITHOUT clearing selection!
    const double scroll_y_before_pan = app.camera().scroll_y;
    PointerPacket pen_down{};
    pen_down.pointer_id = 21;
    pen_down.device = PointerDevice::Pen;
    pen_down.screen_x = 12.0f; // outside page margin (background)
    pen_down.screen_y = 500.0f;
    pen_down.timestamp_ms = mock_clock;
    app.on_pointer_down(pen_down);
    mock_clock += 16;
    PointerPacket pen_move = pen_down;
    pen_move.screen_y = 420.0f;
    pen_move.timestamp_ms = mock_clock;
    app.on_pointer_move_batch(&pen_move, 1);
    mock_clock += 80;
    pen_move.timestamp_ms = mock_clock;
    app.on_pointer_up(pen_move);

    CHECK(app.camera().scroll_y > scroll_y_before_pan + 20.0, "Pen background drag must scroll camera");
    SnSelectionInfo si_after_pan{};
    CHECK(sn_selection_get_info(app.engine(), &si_after_pan) && si_after_pan.active && si_after_pan.image_count == 1u &&
              si_after_pan.single_kind == SN_SEL_IMAGE,
          "Pen background pan must NOT deselect a selected object");
    int32_t sel_pidx_after = -1;
    SnImageView iv_after{};
    CHECK(sn_image_get_selected(app.engine(), &sel_pidx_after, &iv_after),
          "Pen background pan must preserve selected_image state");

    // 3. Paste image via Ctrl+V at new scrolled position -> must appear selected at new viewport center
    const double view_cy_paste = app.camera().scroll_y + (800.0 - 52.0) * 0.5 / app.camera().zoom;
    app.on_key_down('V', true, false, false);
    int32_t paste_pidx = -1;
    SnImageView pv{};
    CHECK(sn_image_get_selected(app.engine(), &paste_pidx, &pv) && paste_pidx >= 1,
          "Ctrl+V pasted image must be selected on visible page");
    SnPageInfo paste_page{};
    CHECK(sn_doc_get_page_info(app.engine(), static_cast<size_t>(paste_pidx), &paste_page), "Paste page info");
    const double paste_cy_canvas = paste_page.offset_y + pv.y + pv.height * 0.5;
    CHECK(std::abs(paste_cy_canvas - view_cy_paste) < 60.0,
          "Ctrl+V pasted image Y center must match current visible viewport center");

    // 4. Multi-object selection + Pen background pan -> must preserve ALL selected objects!
    // Select both images on the page via marquee
    sn_select_rect(
        app.engine(),
        SnRect{
            -paste_page.width * 0.5,
            paste_page.offset_y,
            paste_page.width * 0.5,
            paste_page.offset_y + paste_page.height
        },
        false
    );
    SnSelectionInfo multi_before{};
    CHECK(sn_selection_get_info(app.engine(), &multi_before) && multi_before.active && multi_before.image_count >= 2u,
          "Marquee selection must select multiple objects");

    const double scroll_y_multi = app.camera().scroll_y;
    mock_clock += 100;
    pen_down.screen_y = 480.0f;
    pen_down.timestamp_ms = mock_clock;
    app.on_pointer_down(pen_down);
    mock_clock += 16;
    pen_move.screen_y = 410.0f;
    pen_move.timestamp_ms = mock_clock;
    app.on_pointer_move_batch(&pen_move, 1);
    mock_clock += 80;
    pen_move.timestamp_ms = mock_clock;
    app.on_pointer_up(pen_move);

    CHECK(app.camera().scroll_y > scroll_y_multi + 20.0, "Pen background drag must scroll camera in multi-select");
    SnSelectionInfo multi_after{};
    CHECK(sn_selection_get_info(app.engine(), &multi_after) && multi_after.active &&
              multi_after.image_count == multi_before.image_count,
          "Pen background pan must NOT deselect multi-selected objects");
}

} // namespace

int main() {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    std::setvbuf(stderr, nullptr, _IONBF, 0);
    std::printf("[INFO] Running SwiftNoteS_Tests...\n");
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    test_ffi_abi_layout_contract();
    std::printf("[INFO] 1/13 ABI layout OK\n");
    test_bmp_unpacker_guards();
    std::printf("[INFO] 2/13 BMP unpacker OK\n");
    test_win32_pdf_vietnamese_path_and_errors();
    std::printf("[INFO] 3/13 Win32 PDF Vietnamese OK\n");
    test_app_open_corrupt_pdf_preserves_current_document();
    std::printf("[INFO] 4/13 Corrupt PDF preserve OK\n");
    test_async_pdf_worker_non_blocking();
    std::printf("[INFO] 5/13 Async PDF worker OK\n");
    test_app_controller_inking_undo_and_text_idle_cadence();
    std::printf("[INFO] 6/13 App controller OK\n");
    test_win32_diagnostics_rotation_and_logging();
    std::printf("[INFO] 7/13 Diagnostics rotation OK\n");
    test_unsaved_changes_guard_modal();
    std::printf("[INFO] 8/13 Unsaved Changes Modal guard OK\n");
    test_close_guard_and_drag_drop();
    std::printf("[INFO] 9/13 Close Guard & Drag-and-Drop OK\n");
    test_multitab_print_and_accessibility();
    std::printf("[INFO] 10/13 Multi-Tab, Print & Accessibility OK\n");
    test_win32_pdf_hd_crop_and_proportional_clamping();
    std::printf("[INFO] 11/13 Win32 PDF HD Crop & Proportional Clamping OK\n");
    test_smooth_wheel_and_stutter_resilient_pan_physics();
    std::printf("[INFO] 12/13 Smooth Wheel & Stutter-Resilient Pan Physics OK\n");
    test_image_import_paste_viewport_center_and_pen_bg_pan_keeps_selection();
    std::printf("[INFO] 13/13 Image Import/Paste Viewport Center & Pen Background Pan Selection OK\n");
    swiftnote::clear_win32_pdf_cache();
    swiftnote::shutdown_win32_pdf_worker();
    CoUninitialize();

    if (g_failures == 0) {
        std::printf("[PASS] All Phase 2-5.5 Win32/PDF/UTF-8/ABI/Controller/Diag/Unsaved C++ tests passed!\n");
        return 0;
    }
    std::fprintf(stderr, "[FAIL] %d assertion(s) failed.\n", g_failures);
    return 1;
}
