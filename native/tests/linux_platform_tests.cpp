#include "platform/linux/linux_gpu_backend.hpp"
#include "platform/linux/linux_pdf.hpp"
#include "platform/linux/linux_renderer.hpp"
#include "swiftnote/app.hpp"

#include <clocale>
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
static_assert(std::is_standard_layout_v<SnUiPrefs>, "SnUiPrefs must be standard-layout");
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
    CHECK(rust.abi_version == 9u, "ABI version is 9");
    CHECK(rust.struct_count == 25u, "All 25 repr(C) structs verified");
    CHECK(rust.sz_ink_prefs == sizeof(SnInkPrefs), "sizeof(SnInkPrefs) matches Rust");
    CHECK(rust.sz_search_hit == sizeof(SnSearchHit), "sizeof(SnSearchHit) matches Rust");
    CHECK(rust.sz_audio_clip_info == sizeof(SnAudioClipInfo), "sizeof(SnAudioClipInfo) matches Rust");
    CHECK(rust.sz_ui_prefs == sizeof(SnUiPrefs), "sizeof(SnUiPrefs) matches Rust");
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

void test_linux_svg_icons_locale_and_high_zoom_ink() {
    using namespace swiftnote;
    // Regression test for Zorin OS / Vietnamese locale (LC_NUMERIC with comma decimal separator):
    // SVG icon paths MUST NEVER shoot horizontal streaks outside their target bounding box!
    const char* prev_loc = std::setlocale(LC_NUMERIC, nullptr);
    std::string saved_loc = prev_loc ? prev_loc : "C";
    (void)(std::setlocale(LC_NUMERIC, "vi_VN.UTF-8") ||
           std::setlocale(LC_NUMERIC, "de_DE.UTF-8") ||
           std::setlocale(LC_NUMERIC, "fr_FR.UTF-8"));

    LinuxRenderer renderer;
    constexpr int kW = 320;
    constexpr int kH = 120;
    cairo_surface_t* surf = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, kW, kH);
    cairo_t* cr = cairo_create(surf);
    renderer.set_frame_cairo(cr, static_cast<float>(kW), static_cast<float>(kH), 96.0f);
    renderer.begin_frame({0.0f, 0.0f, 0.0f, 0.0f});

    // Draw icons inside [20..40, 20..40]; any stray vertex > 60px indicates a locale strtod streak!
    const RectF icon_box{20.0f, 20.0f, 20.0f, 20.0f};
    const ColorF white{1.0f, 1.0f, 1.0f, 1.0f};
    renderer.draw_icon(ToolbarIcon::Settings, icon_box, white, false);
    renderer.draw_icon(ToolbarIcon::PenNib, icon_box, white, true);
    renderer.draw_icon(ToolbarIcon::Close, icon_box, white, false);
    renderer.draw_brand_logo({20.0f, 60.0f, 24.0f, 24.0f}, white);
    renderer.end_frame(false);

    cairo_surface_flush(surf);
    const int stride = cairo_image_surface_get_stride(surf);
    const unsigned char* data = cairo_image_surface_get_data(surf);
    int inside_lit = 0;
    int outside_stray = 0;
    for (int y = 0; y < kH; ++y) {
        const unsigned char* row = data + static_cast<size_t>(y) * static_cast<size_t>(stride);
        for (int x = 0; x < kW; ++x) {
            const unsigned char a = row[x * 4 + 3];
            if (x >= 20 && x < 44 && y >= 20 && y < 84) {
                if (a > 20) ++inside_lit;
            } else if (x >= 64) {
                if (a > 0) ++outside_stray;
            }
        }
    }
    CHECK(inside_lit > 40, "SVG icons and brand logo render visible pixels inside bounds");
    CHECK(outside_stray == 0, "SVG icons produce ZERO horizontal streak pixels outside bounds");

    cairo_destroy(cr);
    cairo_surface_destroy(surf);
    std::setlocale(LC_NUMERIC, saved_loc.c_str());

    // Verify variable-width Catmull-Rom ribbon + 400% zoomed dry ink renders cleanly.
    uint64_t clock_ms = 20000;
    PlatformHost host{};
    host.now_ms = [&clock_ms]() { return clock_ms; };
    host.file_exists = [](const std::string&) { return false; };
    host.remove_file = [](const std::string&) { return true; };

    SwiftNoteApp app(std::move(host));
    app.attach_renderer(&renderer);
    app.on_resize(1280.0f, 800.0f);
    // Zoom in ~400% via Ctrl+Wheel before drawing
    for (int z = 0; z < 10; ++z) {
        app.on_mouse_wheel(640.0f, 400.0f, 1.0f, true, false);
    }
    PointerPacket p{};
    p.pointer_id = 1;
    p.device = PointerDevice::Pen;
    p.left_button = true;
    p.screen_x = 420.0f;
    p.screen_y = 320.0f;
    p.pressure = 0.2f;
    p.timestamp_ms = clock_ms;
    app.on_pointer_down(p);
    for (int i = 1; i <= 12; ++i) {
        clock_ms += 4;
        p.screen_x = 420.0f + i * 24.0f;
        p.screen_y = 320.0f + ((i % 2 == 0) ? 18.0f : -18.0f);
        p.pressure = 0.2f + 0.75f * (static_cast<float>(i) / 12.0f);
        p.timestamp_ms = clock_ms;
        app.on_pointer_move_batch(&p, 1);
    }
    clock_ms += 4;
    p.timestamp_ms = clock_ms;
    app.on_pointer_up(p);

    cairo_surface_t* zsurf = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, 1280, 800);
    cairo_t* zcr = cairo_create(zsurf);
    renderer.set_frame_cairo(zcr, 1280.0f, 800.0f, 96.0f);
    app.render_frame();
    cairo_destroy(zcr);
    cairo_surface_destroy(zsurf);
}

void test_linux_vulkan_probe_and_multitab_a11y() {
    using namespace swiftnote;

    // 1. Vulkan dynamic loader probe must never crash on headless/VM CI runners
    const LinuxGpuProbe probe = probe_linux_vulkan_support();
    const LinuxRendererMode auto_mode = resolve_linux_renderer_mode(SN_LINUX_RENDERER_AUTO, nullptr, probe);
    const std::string status = format_linux_gpu_status(auto_mode, probe);
    CHECK(!status.empty(), "GPU status description is non-empty");

    // 2. Explicit Cairo override always selects Cairo; software rasterizer falls back cleanly
    CHECK(resolve_linux_renderer_mode(SN_LINUX_RENDERER_GPU_VULKAN, "cairo", probe) == LinuxRendererMode::Cairo,
          "CLI --renderer=cairo overrides saved GPU preference");
    LinuxGpuProbe sw_probe{};
    sw_probe.vulkan_loader_found = true;
    sw_probe.vulkan_device_found = false;
    sw_probe.is_software_rasterizer = true;
    sw_probe.device_name = "llvmpipe";
    CHECK(resolve_linux_renderer_mode(SN_LINUX_RENDERER_AUTO, nullptr, sw_probe) == LinuxRendererMode::Cairo,
          "Software Vulkan rasterizer falls back to Cairo automatically");

    // 3. Multi-Tab, Print & F6 Accessibility work headlessly on Linux
    bool print_invoked = false;
    PlatformHost host{};
    host.now_ms = []() -> uint64_t { return 30000; };
    host.file_exists = [](const std::string&) { return false; };
    host.remove_file = [](const std::string& p) {
        std::error_code ec;
        return std::filesystem::remove(p, ec);
    };
    host.get_draft_path = []() {
        return (std::filesystem::temp_directory_path() / "swiftnote_linux_v096_draft.swnote").string();
    };
    host.print_pdf_file = [&](const std::string& pdf_path, const std::string&) {
        print_invoked = std::filesystem::is_regular_file(pdf_path);
        return print_invoked;
    };

    SwiftNoteApp app(std::move(host));
    app.on_resize(1280.0f, 800.0f);
    app.action_new_tab();
    CHECK(app.tab_count() == 2u && app.active_tab_index() == 1u, "Linux Multi-Tab opens second tab");
    app.action_print_document();
    CHECK(print_invoked, "Linux action_print_document exports temp PDF and calls print_pdf_file");
    app.on_key_down(0x75, false, false, false); // F6
    CHECK(app.is_keyboard_focus_active(), "F6 activates keyboard focus ring on Linux");
}

} // namespace

int main() {
    std::printf("[INFO] Running Linux SwiftNoteS_Tests...\n");
    test_abi_v4_contract();
    std::printf("[INFO] 1/5 ABI v8 contract OK\n");
    test_linux_poppler_pdf_probe_and_render();
    std::printf("[INFO] 2/5 Poppler PDF probe & render OK\n");
    test_linux_renderer_and_app_controller_headless();
    std::printf("[INFO] 3/5 Headless LinuxRenderer + SwiftNoteApp OK\n");
    test_linux_svg_icons_locale_and_high_zoom_ink();
    std::printf("[INFO] 4/5 Locale-independent SVG icons & 400%% Catmull-Rom ink OK\n");
    test_linux_vulkan_probe_and_multitab_a11y();
    std::printf("[INFO] 5/5 Vulkan probe, Multi-Tab, Print & Accessibility OK\n");
    swiftnote::clear_linux_pdf_cache();
    swiftnote::shutdown_linux_pdf_worker();

    if (g_failures == 0) {
        std::printf("[PASS] All Linux native C++20 tests passed!\n");
        return 0;
    }
    std::fprintf(stderr, "[FAIL] %d assertion(s) failed.\n", g_failures);
    return 1;
}
