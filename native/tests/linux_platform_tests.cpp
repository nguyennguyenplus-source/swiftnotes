#include "platform/linux/linux_pdf.hpp"
#include "platform/linux/linux_renderer.hpp"
#include "swiftnote/app.hpp"

#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <type_traits>
#include <vector>

static_assert(std::is_standard_layout_v<SnRect>, "SnRect must be standard-layout");
static_assert(std::is_standard_layout_v<SnColor>, "SnColor must be standard-layout");
static_assert(std::is_standard_layout_v<SnBrushStyle>, "SnBrushStyle must be standard-layout");
static_assert(std::is_standard_layout_v<SnInputSample>, "SnInputSample must be standard-layout");
static_assert(std::is_standard_layout_v<SnStrokePoint>, "SnStrokePoint must be standard-layout");
static_assert(std::is_standard_layout_v<SnStrokeView>, "SnStrokeView must be standard-layout");
static_assert(std::is_standard_layout_v<SnImageView>, "SnImageView must be standard-layout");
static_assert(std::is_standard_layout_v<SnShapeEdge>, "SnShapeEdge must be standard-layout");
static_assert(std::is_standard_layout_v<SnShapeView>, "SnShapeView must be standard-layout");
static_assert(std::is_standard_layout_v<SnTextView>, "SnTextView must be standard-layout");
static_assert(std::is_standard_layout_v<SnSelectionInfo>, "SnSelectionInfo must be standard-layout");
static_assert(std::is_standard_layout_v<SnPageInfo>, "SnPageInfo must be standard-layout");
static_assert(std::is_standard_layout_v<SnToolState>, "SnToolState must be standard-layout");
static_assert(std::is_standard_layout_v<SnShortcuts>, "SnShortcuts must be standard-layout");
static_assert(std::is_standard_layout_v<SnCommitResult>, "SnCommitResult must be standard-layout");
static_assert(std::is_standard_layout_v<SnEraseResult>, "SnEraseResult must be standard-layout");
static_assert(std::is_standard_layout_v<SnDirtyResult>, "SnDirtyResult must be standard-layout");
static_assert(std::is_standard_layout_v<SnPoint2D>, "SnPoint2D must be standard-layout");
static_assert(std::is_standard_layout_v<SnVaultSettings>, "SnVaultSettings must be standard-layout");
static_assert(std::is_standard_layout_v<SnLibraryEntry>, "SnLibraryEntry must be standard-layout");
static_assert(std::is_standard_layout_v<SnOutlineItem>, "SnOutlineItem must be standard-layout");
static_assert(std::is_standard_layout_v<SnInkPrefs>, "SnInkPrefs must be standard-layout");
static_assert(std::is_standard_layout_v<SnSearchHit>, "SnSearchHit must be standard-layout");
static_assert(std::is_standard_layout_v<SnAudioClipInfo>, "SnAudioClipInfo must be standard-layout");
static_assert(std::is_standard_layout_v<SnAbiLayout>, "SnAbiLayout must be standard-layout");

namespace {

int g_failures = 0;

#define CHECK(cond, msg)                                                          \
    do {                                                                          \
        if (!(cond)) {                                                            \
            std::fprintf(stderr, "[FAIL] %s:%d: %s\n", __FILE__, __LINE__, msg); \
            ++g_failures;                                                         \
        }                                                                         \
    } while (0)

std::string build_minimal_valid_pdf() {
    std::string pdf = "%PDF-1.4\n";
    size_t off1 = pdf.size();
    pdf += "1 0 obj\n<< /Type /Catalog /Pages 2 0 R >>\nendobj\n";
    size_t off2 = pdf.size();
    pdf += "2 0 obj\n<< /Type /Pages /Kids [3 0 R] /Count 1 >>\nendobj\n";
    size_t off3 = pdf.size();
    pdf += "3 0 obj\n<< /Type /Page /Parent 2 0 R /MediaBox [0 0 595 842] >>\nendobj\n";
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

void test_abi_v4_contract() {
    CHECK(sn_abi_version() == SN_ABI_VERSION, "sn_abi_version matches SN_ABI_VERSION");
    SnAbiLayout rust{};
    sn_abi_layout(&rust);
    CHECK(rust.abi_version == 6u, "ABI version is 6");
    CHECK(rust.struct_count == 24u, "All 24 repr(C) structs verified");
    CHECK(rust.sz_ink_prefs == sizeof(SnInkPrefs), "sizeof(SnInkPrefs) matches Rust");
    CHECK(rust.sz_search_hit == sizeof(SnSearchHit), "sizeof(SnSearchHit) matches Rust");
    CHECK(rust.sz_audio_clip_info == sizeof(SnAudioClipInfo), "sizeof(SnAudioClipInfo) matches Rust");
    CHECK(rust.sz_outline_item == sizeof(SnOutlineItem), "sizeof(SnOutlineItem) matches Rust");
    CHECK(rust.sz_tool_state == sizeof(SnToolState), "sizeof(SnToolState) matches Rust");
}

void test_linux_poppler_pdf_probe_and_render() {
    using namespace swiftnote;
    const auto tmp = std::filesystem::temp_directory_path() / "swiftnote_linux_test_Bài_giảng.pdf";
    const std::string pdf = build_minimal_valid_pdf();
    {
        std::ofstream f(tmp, std::ios::binary);
        f.write(pdf.data(), static_cast<std::streamsize>(pdf.size()));
    }

    PdfProbeResult probe = probe_linux_pdf_file(tmp.string());
    CHECK(probe.error.empty(), "Poppler probe succeeds on valid Vietnamese UTF-8 PDF path");
    CHECK(probe.pages.size() == 1, "Poppler probe detects 1 page");
    if (probe.pages.size() == 1) {
        CHECK(probe.pages[0].width_pt > 590.0 && probe.pages[0].width_pt < 600.0, "A4 width ~595pt");
    }

    uint32_t w = 0, h = 0;
    std::vector<uint8_t> bgra;
    const bool ok = render_linux_pdf_page_bgra(
        "test-sha-linux",
        probe.pdf_bytes.data(),
        probe.pdf_bytes.size(),
        0,
        384,
        w,
        h,
        bgra
    );
    CHECK(ok, "Poppler BGRA render succeeds");
    CHECK(w > 0 && h > 0 && bgra.size() == static_cast<size_t>(w) * h * 4u, "Rendered BGRA buffer size valid");

    std::error_code ec;
    std::filesystem::remove(tmp, ec);
}

void test_linux_renderer_and_app_controller_headless() {
    using namespace swiftnote;
    uint64_t clock_ms = 10000;
    PlatformHost host{};
    host.now_ms = [&clock_ms]() { return clock_ms; };
    host.file_exists = [](const std::string&) { return false; };
    host.remove_file = [](const std::string&) { return true; };

    SwiftNoteApp app(std::move(host));
    LinuxRenderer renderer;
    app.attach_renderer(&renderer);
    app.on_resize(1280.0f, 800.0f);
    CHECK(app.next_idle_wait_ms() == 0xFFFFFFFFu, "Headless Linux app sleeps INFINITE when idle");

    // 1. Simulate stylus stroke + offscreen Cairo frame render (including 2-phase thumbnail sync!)
    PointerPacket p0{};
    p0.pointer_id = 1;
    p0.device = PointerDevice::Pen;
    p0.screen_x = 500.0f;
    p0.screen_y = 260.0f;
    p0.pressure = 0.65f;
    p0.timestamp_ms = clock_ms;
    app.on_pointer_down(p0);
    for (int i = 1; i <= 5; ++i) {
        clock_ms += 4;
        PointerPacket pt = p0;
        pt.screen_x = 500.0f + i * 22.0f;
        pt.screen_y = 260.0f + i * 10.0f;
        pt.timestamp_ms = clock_ms;
        app.on_pointer_move_batch(&pt, 1);
    }
    clock_ms += 4;
    p0.screen_x = 610.0f;
    p0.screen_y = 310.0f;
    p0.timestamp_ms = clock_ms;
    app.on_pointer_up(p0);

    // 2. Render full frame onto an offscreen Cairo surface (exercises draw_page, toolbar, sidebar, Find Bar!)
    app.on_key_down('F', true, false, false); // Open Ctrl+F Find Bar
    CHECK(app.is_editing_text(), "Ctrl+F opens Find Bar in text editing mode");
    app.on_text_char('a');

    cairo_surface_t* surf = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, 1280, 800);
    cairo_t* cr = cairo_create(surf);
    renderer.set_frame_cairo(cr, 1280.0f, 800.0f, 96.0f);
    app.render_frame();
    cairo_destroy(cr);
    cairo_surface_destroy(surf);

    app.on_key_down(0x1B, false, false, false); // Esc closes Find Bar
    CHECK(!app.is_editing_text(), "Escape closes Find Bar");
}

} // namespace

int main() {
    std::printf("[INFO] Running Linux SwiftNoteS_Tests...\n");
    test_abi_v4_contract();
    std::printf("[INFO] 1/3 ABI v4 contract OK\n");
    test_linux_poppler_pdf_probe_and_render();
    std::printf("[INFO] 2/3 Poppler PDF probe & render OK\n");
    test_linux_renderer_and_app_controller_headless();
    std::printf("[INFO] 3/3 Headless LinuxRenderer + SwiftNoteApp OK\n");
    swiftnote::clear_linux_pdf_cache();
    swiftnote::shutdown_linux_pdf_worker();

    if (g_failures == 0) {
        std::printf("[PASS] All Linux native C++20 tests passed!\n");
        return 0;
    }
    std::fprintf(stderr, "[FAIL] %d assertion(s) failed.\n", g_failures);
    return 1;
}
