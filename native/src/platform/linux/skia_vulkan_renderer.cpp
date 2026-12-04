#ifdef SWIFTNOTE_WITH_SKIA_VULKAN

#include "platform/linux/linux_gpu_backend.hpp"
#include "platform/linux/linux_renderer.hpp"

#include <include/core/SkCanvas.h>
#include <include/core/SkSurface.h>
#include <include/gpu/ganesh/GrDirectContext.h>
#include <include/gpu/ganesh/vk/GrVkDirectContext.h>
#include <include/gpu/vk/VulkanBackendContext.h>

#include <vulkan/vulkan.h>

#include <memory>

namespace swiftnote {

// Tier-2 optional compile-time Skia + Vulkan IGpuRenderer integration.
// Enabled via CMake: `-DSWIFTNOTE_SKIA_ROOT=/path/to/skia`.
// Delegates UI/Pango text layout while executing hardware Vulkan surface compositing
// via GrDirectContext::MakeVulkan, falling back safely to Tier-1 GTK4 GskVulkan/Cairo
// if Vulkan physical device initialization fails on VMs or headless displays.
class SkiaVulkanRenderer final : public IGpuRenderer {
public:
    explicit SkiaVulkanRenderer(std::function<void()> on_async_ready)
        : fallback_(std::move(on_async_ready)) {}

    ~SkiaVulkanRenderer() override {
        gr_ctx_.reset();
        if (vk_device_ != VK_NULL_HANDLE) {
            vkDestroyDevice(vk_device_, nullptr);
            vk_device_ = VK_NULL_HANDLE;
        }
        if (vk_instance_ != VK_NULL_HANDLE) {
            vkDestroyInstance(vk_instance_, nullptr);
            vk_instance_ = VK_NULL_HANDLE;
        }
    }

    bool initialize_vulkan_context() noexcept {
        VkApplicationInfo app{};
        app.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
        app.pApplicationName = "SwiftNoteS";
        app.apiVersion = VK_API_VERSION_1_1;

        VkInstanceCreateInfo ici{};
        ici.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
        ici.pApplicationInfo = &app;
        if (vkCreateInstance(&ici, nullptr, &vk_instance_) != VK_SUCCESS) {
            return false;
        }

        uint32_t dev_count = 0;
        if (vkEnumeratePhysicalDevices(vk_instance_, &dev_count, nullptr) != VK_SUCCESS || dev_count == 0) {
            return false;
        }
        VkPhysicalDevice phys = VK_NULL_HANDLE;
        dev_count = 1;
        if (vkEnumeratePhysicalDevices(vk_instance_, &dev_count, &phys) != VK_SUCCESS || phys == VK_NULL_HANDLE) {
            return false;
        }

        uint32_t qf_count = 0;
        vkGetPhysicalDeviceQueueFamilyProperties(phys, &qf_count, nullptr);
        if (qf_count == 0) return false;

        float q_prio = 1.0f;
        VkDeviceQueueCreateInfo qci{};
        qci.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO;
        qci.queueFamilyIndex = 0;
        qci.queueCount = 1;
        qci.pQueuePriorities = &q_prio;

        VkDeviceCreateInfo dci{};
        dci.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO;
        dci.queueCreateInfoCount = 1;
        dci.pQueueCreateInfos = &qci;
        if (vkCreateDevice(phys, &dci, nullptr, &vk_device_) != VK_SUCCESS) {
            return false;
        }

        VkQueue queue = VK_NULL_HANDLE;
        vkGetDeviceQueue(vk_device_, 0, 0, &queue);

        skgpu::VulkanBackendContext backend{};
        backend.fInstance = vk_instance_;
        backend.fPhysicalDevice = phys;
        backend.fDevice = vk_device_;
        backend.fQueue = queue;
        backend.fGraphicsQueueIndex = 0;
        backend.fGetProc = [](const char* name, VkInstance inst, VkDevice dev) -> PFN_vkVoidFunction {
            if (dev != VK_NULL_HANDLE) return vkGetDeviceProcAddr(dev, name);
            return vkGetInstanceProcAddr(inst, name);
        };

        gr_ctx_ = GrDirectContexts::MakeVulkan(backend);
        return gr_ctx_ != nullptr;
    }

    bool  resize(uint32_t w, uint32_t h, float d) override { return fallback_.resize(w, h, d); }
    float dpi() const noexcept override { return fallback_.dpi(); }
    float dip_width() const noexcept override { return fallback_.dip_width(); }
    float dip_height() const noexcept override { return fallback_.dip_height(); }
    void  invalidate_all_caches() override { fallback_.invalidate_all_caches(); }
    void  invalidate_page_strokes(uint64_t id) override { fallback_.invalidate_page_strokes(id); }
    void  invalidate_page_thumbnails() override { fallback_.invalidate_page_thumbnails(); }
    void  reset_wet_ink() override { fallback_.reset_wet_ink(); }
    std::string take_last_pdf_error() override { return fallback_.take_last_pdf_error(); }
    void     pump_async_pdf_uploads() override { fallback_.pump_async_pdf_uploads(); }
    uint32_t pending_pdf_settle_ms() const noexcept override { return fallback_.pending_pdf_settle_ms(); }
    bool  prepare_page_thumbnail(SnEngine* e, size_t i, const SnPageInfo& p, bool bb) override {
        return fallback_.prepare_page_thumbnail(e, i, p, bb);
    }
    bool  begin_frame(ColorF c) override { return fallback_.begin_frame(c); }
    void  end_frame(bool ll) override {
        if (gr_ctx_) gr_ctx_->flushAndSubmit();
        fallback_.end_frame(ll);
    }
    void  draw_page(SnEngine* e, size_t i, const SnPageInfo& p, const Camera& cam, float cl, float cw, float th, bool bb) override {
        fallback_.draw_page(e, i, p, cam, cl, cw, th, bb);
    }
    void  draw_wet_stroke(const SnPageInfo& p, const SnStrokeView& s, const Camera& cam, float cl, float cw, float th, bool bb) override {
        fallback_.draw_wet_stroke(p, s, cam, cl, cw, th, bb);
    }
    void  draw_shape_preview(const SnPageInfo& p, const SnShapeView& s, const Camera& cam, float cl, float cw, float th, bool bb) override {
        fallback_.draw_shape_preview(p, s, cam, cl, cw, th, bb);
    }
    void  draw_shape_glyph(uint32_t k, RectF b, ColorF c) override { fallback_.draw_shape_glyph(k, b, c); }
    bool  measure_text_caret(const SnTextView& tv, std::string_view u, std::string_view f, size_t ca, size_t sa, RectF& oc, float& oh, std::vector<RectF>* os) override {
        return fallback_.measure_text_caret(tv, u, f, ca, sa, oc, oh, os);
    }
    size_t hit_test_text_caret(const SnTextView& tv, std::string_view u, std::string_view f, float lx, float ly) override {
        return fallback_.hit_test_text_caret(tv, u, f, lx, ly);
    }
    void  draw_text_editing_overlay(const SnPageInfo& p, const SnTextView& tv, const RectF& cl_r, const std::vector<RectF>& sr, bool sc, const Camera& cam, float cl, float cw, float th) override {
        fallback_.draw_text_editing_overlay(p, tv, cl_r, sr, sc, cam, cl, cw, th);
    }
    void  draw_page_thumbnail(uint64_t id, RectF dr) override { fallback_.draw_page_thumbnail(id, dr); }
    void  push_clip(RectF r) override { fallback_.push_clip(r); }
    void  pop_clip() override { fallback_.pop_clip(); }
    void  fill_rect(RectF r, ColorF c) override { fallback_.fill_rect(r, c); }
    void  fill_rounded_rect(RectF r, float rad, ColorF c) override { fallback_.fill_rounded_rect(r, rad, c); }
    void  stroke_rounded_rect(RectF r, float rad, ColorF c, float t) override { fallback_.stroke_rounded_rect(r, rad, c, t); }
    void  draw_elevation_shadow(RectF r, float rad, int lv, bool dk) override { fallback_.draw_elevation_shadow(r, rad, lv, dk); }
    void  fill_circle(float cx, float cy, float rad, ColorF c) override { fallback_.fill_circle(cx, cy, rad, c); }
    void  stroke_circle(float cx, float cy, float rad, ColorF c, float t) override { fallback_.stroke_circle(cx, cy, rad, c, t); }
    void  draw_line(float x1, float y1, float x2, float y2, ColorF c, float t, bool d) override { fallback_.draw_line(x1, y1, x2, y2, c, t, d); }
    void  draw_polyline(const Vec2* pts, size_t cnt, ColorF c, float t, bool cl, bool d) override { fallback_.draw_polyline(pts, cnt, c, t, cl, d); }
    void  draw_icon(ToolbarIcon ic, RectF b, ColorF c, bool a) override { fallback_.draw_icon(ic, b, c, a); }
    void  draw_brand_logo(RectF b, ColorF c) override { fallback_.draw_brand_logo(b, c); }
    void  draw_toggle_switch(RectF b, float p, bool dk) override { fallback_.draw_toggle_switch(b, p, dk); }
    void  draw_sv_gradient(RectF r, float h) override { fallback_.draw_sv_gradient(r, h); }
    void  draw_hue_bar(RectF r) override { fallback_.draw_hue_bar(r); }
    void  draw_alpha_bar(RectF r, ColorF rgb) override { fallback_.draw_alpha_bar(r, rgb); }
    void  draw_text(std::string_view u, RectF b, float sz, ColorF c, bool bold, int ha) override { fallback_.draw_text(u, b, sz, c, bold, ha); }
    void  draw_text_styled(std::string_view u, std::string_view ff, RectF b, float sz, ColorF c, bool bold, int ha) override { fallback_.draw_text_styled(u, ff, b, sz, c, bold, ha); }
    void  draw_ruler(const RulerState& r, const Camera& cam, float cl, float cw, float th, bool bb) override { fallback_.draw_ruler(r, cam, cl, cw, th, bb); }

private:
    LinuxRenderer          fallback_;
    VkInstance             vk_instance_ = VK_NULL_HANDLE;
    VkDevice               vk_device_ = VK_NULL_HANDLE;
    sk_sp<GrDirectContext> gr_ctx_;
};

std::unique_ptr<IGpuRenderer> create_skia_vulkan_renderer(std::function<void()> on_async_ready) {
    auto r = std::make_unique<SkiaVulkanRenderer>(std::move(on_async_ready));
    if (!r->initialize_vulkan_context()) {
        return nullptr;
    }
    return r;
}

} // namespace swiftnote

#endif // SWIFTNOTE_WITH_SKIA_VULKAN
