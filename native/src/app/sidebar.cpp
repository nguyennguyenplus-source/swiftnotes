#include "swiftnote/app.hpp"
#include "swiftnote/i18n.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace swiftnote {

namespace {

constexpr float kCardPadX = 22.0f;
constexpr float kCardGapY = 16.0f;
constexpr float kHeaderH = 40.0f;
constexpr float kFooterH = 50.0f;
constexpr float kCardLabelH = 22.0f;

inline float clamp_f(float v, float lo, float hi) noexcept {
    return v < lo ? lo : (v > hi ? hi : v);
}

} // namespace

RectF SwiftNoteApp::sidebar_card_rect(size_t index) const noexcept {
    const float top = top_chrome_clearance();
    const float w = kSidebarFullWidth - kCardPadX * 2.0f;
    const float h = 192.0f;
    const float stride = h + kCardLabelH + kCardGapY;
    const float x = (sidebar_visual_w_ - kSidebarFullWidth) + kCardPadX;
    const float y = top + kHeaderH + 10.0f + static_cast<float>(index) * stride - sidebar_scroll_y_;
    return {x, y, w, h};
}

RectF SwiftNoteApp::sidebar_add_btn_rect() const noexcept {
    const float x = (sidebar_visual_w_ - kSidebarFullWidth) + 14.0f;
    return {x, viewport_h_ - kFooterH + 9.0f, kSidebarFullWidth - 28.0f, 32.0f};
}

void SwiftNoteApp::clamp_sidebar_scroll() {
    if (!engine_) return;
    const size_t n = sn_doc_page_count(engine_);
    const float stride = 192.0f + kCardLabelH + kCardGapY;
    const float content_h = 20.0f + static_cast<float>(n) * stride;
    const float view_h = std::max(60.0f, viewport_h_ - top_chrome_clearance() - kHeaderH - kFooterH);
    const float max_scroll = std::max(0.0f, content_h - view_h);
    sidebar_scroll_y_ = clamp_f(sidebar_scroll_y_, 0.0f, max_scroll);
}

void SwiftNoteApp::scroll_to_page_smooth(size_t page_index) {
    if (!engine_) return;
    SnPageInfo pi{};
    if (sn_doc_get_page_info(engine_, page_index, &pi)) {
        smooth_scroll_target_y_ = pi.offset_y - (is_floating_pill() ? 60.0 / camera_.zoom : 12.0 / camera_.zoom);
        smooth_scroll_active_ = true;
        wheel_smooth_active_ = false;
        scroll_vel_x_ = 0.0;
        scroll_vel_y_ = 0.0;
        if (host_.request_redraw) host_.request_redraw();
    }
}

void SwiftNoteApp::prepare_sidebar_thumbnails() {
    if (!renderer_ || !engine_) return;
    const bool bb = is_blackboard();
    const size_t n = sn_doc_page_count(engine_);
    const float list_top = top_chrome_clearance() + kHeaderH;
    const float list_bot = viewport_h_ - kFooterH;
    int baked_this_frame = 0;

    for (size_t i = 0; i < n; ++i) {
        const RectF rc = sidebar_card_rect(i);
        if (rc.bottom() + kCardLabelH < list_top - 100.0f || rc.y > list_bot + 100.0f) {
            continue;
        }
        SnPageInfo pi{};
        if (sn_doc_get_page_info(engine_, i, &pi)) {
            if (renderer_->prepare_page_thumbnail(engine_, i, pi, bb)) {
                ++baked_this_frame;
                if (baked_this_frame >= 1) {
                    if (host_.request_redraw) host_.request_redraw();
                    break;
                }
            }
        }
    }
}

void SwiftNoteApp::render_sidebar(IGpuRenderer& r) {
    if (!engine_ || sidebar_visual_w_ <= 1.0f) return;

    const bool dark_ui = effective_dark_ui();
    const UiTheme thm = make_ui_theme(dark_ui);
    const float top = top_chrome_clearance();

    const RectF panel{0.0f, top, sidebar_visual_w_, std::max(1.0f, viewport_h_ - top)};
    r.push_clip(panel);

    // Opaque Solid Sidebar surface + crisp 1px hairlines
    r.fill_rect(panel, thm.sidebar_bg);
    if (is_floating_pill()) {
        r.draw_line(0.0f, top + 0.5f, sidebar_visual_w_, top + 0.5f, thm.bar_border, 1.0f, false);
    }
    r.draw_line(sidebar_visual_w_ - 0.5f, top, sidebar_visual_w_ - 0.5f, viewport_h_, thm.bar_border, 1.0f, false);

    // Header: Segmented [Pages | Outline] when PDF has Table of Contents, else "Pages (N)"
    const float hdr_x = sidebar_visual_w_ - kSidebarFullWidth;
    const size_t n = sn_doc_page_count(engine_);
    const bool vi = is_vi();
    const bool has_outline = !doc_outline_.empty();
    if (has_outline) {
        const RectF seg{hdr_x + 12.0f, top + 7.0f, kSidebarFullWidth - 24.0f, 26.0f};
        r.fill_rounded_rect(seg, 7.0f, thm.segment_bg);
        const float half_w = (seg.w - 4.0f) * 0.5f;
        const RectF tab_pages{seg.x + 2.0f, seg.y + 2.0f, half_w, seg.h - 4.0f};
        const RectF tab_out{seg.x + 2.0f + half_w, seg.y + 2.0f, half_w, seg.h - 4.0f};
        const RectF active_pill = sidebar_show_outline_ ? tab_out : tab_pages;
        r.fill_rounded_rect(active_pill, 5.5f, thm.segment_pill);
        r.stroke_rounded_rect(active_pill, 5.5f, thm.divider, 0.8f);
        r.draw_text(tr(vi, "Pages", "Trang"), tab_pages, 11.2f, !sidebar_show_outline_ ? thm.accent : thm.text_secondary, !sidebar_show_outline_, 1);
        r.draw_text(tr(vi, "Outline", "Mục lục"), tab_out, 11.2f, sidebar_show_outline_ ? thm.accent : thm.text_secondary, sidebar_show_outline_, 1);
    } else {
        char hdr_buf[64]{};
        std::snprintf(hdr_buf, sizeof(hdr_buf), tr(vi, "Pages (%zu)", "Trang (%zu)"), n);
        r.draw_text(hdr_buf, {hdr_x + 16.0f, top, kSidebarFullWidth - 32.0f, kHeaderH}, 12.6f, thm.text_primary, true, 0);
    }
    r.draw_line(hdr_x, top + kHeaderH - 0.5f, sidebar_visual_w_, top + kHeaderH - 0.5f, thm.divider, 1.0f, false);

    // Virtualized scrollable thumbnail OR PDF Outline list
    const RectF list_clip{0.0f, top + kHeaderH, sidebar_visual_w_, std::max(1.0f, viewport_h_ - top - kHeaderH - kFooterH)};
    r.push_clip(list_clip);

    const double mid_cy = camera_.scroll_y + static_cast<double>(viewport_h_ - canvas_top_y()) * 0.35 / camera_.zoom;
    const int32_t current_page = sn_doc_page_index_at_y(engine_, mid_cy);

    if (has_outline && sidebar_show_outline_) {
        constexpr float kRowH = 30.0f;
        const float max_scroll = std::max(0.0f, static_cast<float>(doc_outline_.size()) * kRowH + 16.0f - list_clip.h);
        sidebar_outline_scroll_y_ = clamp_f(sidebar_outline_scroll_y_, 0.0f, max_scroll);
        for (size_t i = 0; i < doc_outline_.size(); ++i) {
            const auto& row = doc_outline_[i];
            const float ry = list_clip.y + 8.0f + static_cast<float>(i) * kRowH - sidebar_outline_scroll_y_;
            if (ry + kRowH < list_clip.y || ry > list_clip.bottom()) continue;
            const RectF rrc{hdr_x + 8.0f, ry, kSidebarFullWidth - 16.0f, kRowH - 2.0f};
            const bool is_cur = (static_cast<int32_t>(row.page_index) == current_page);
            const bool hov = rrc.contains(hover_sx_, hover_sy_);
            if (is_cur) {
                r.fill_rounded_rect(rrc, 6.0f, thm.active_tint);
            } else if (hov) {
                r.fill_rounded_rect(rrc, 6.0f, thm.hover_bg);
            }
            const float indent = std::min<float>(static_cast<float>(row.depth) * 11.0f, 36.0f);
            r.draw_text(
                row.title,
                {rrc.x + 8.0f + indent, rrc.y, rrc.w - 40.0f - indent, rrc.h},
                row.depth == 0 ? 11.8f : 11.0f,
                is_cur ? thm.accent : (row.depth == 0 ? thm.text_primary : thm.text_secondary),
                row.depth == 0 || is_cur,
                0
            );
            char pbuf[16]{};
            std::snprintf(pbuf, sizeof(pbuf), "%zu", row.page_index + 1);
            r.draw_text(pbuf, {rrc.right() - 32.0f, rrc.y, 26.0f, rrc.h}, 10.4f, is_cur ? thm.accent : thm.text_disabled, false, 2);
        }
        r.pop_clip();

        // Footer "+ Add Page"
        const RectF footer{hdr_x, viewport_h_ - kFooterH, kSidebarFullWidth, kFooterH};
        r.fill_rect(footer, thm.sidebar_bg);
        r.draw_line(hdr_x, footer.y + 0.5f, sidebar_visual_w_, footer.y + 0.5f, thm.divider, 1.0f, false);
        const RectF add_btn = sidebar_add_btn_rect();
        const bool add_hov = add_btn.contains(hover_sx_, hover_sy_);
        r.fill_rounded_rect(add_btn, 8.0f, add_hov ? thm.accent_hover : thm.accent);
        r.draw_text(tr(vi, "+ Add Page", "+ Thêm trang"), add_btn, 12.2f, {1.0f, 1.0f, 1.0f, 1.0f}, true, 1);
        r.pop_clip();
        return;
    }

    for (size_t i = 0; i < n; ++i) {
        const RectF card = sidebar_card_rect(i);
        if (card.bottom() + kCardLabelH < list_clip.y || card.y > list_clip.bottom()) {
            continue;
        }
        const bool is_dragged = (sidebar_dragging_ && static_cast<int32_t>(i) == sidebar_pressed_idx_);
        const bool is_current = (static_cast<int32_t>(i) == current_page);
        const bool is_hovered = (!sidebar_dragging_ && card.contains(hover_sx_, hover_sy_));

        SnPageInfo pi{};
        if (!sn_doc_get_page_info(engine_, i, &pi)) continue;

        if (is_dragged) {
            r.fill_rounded_rect(card, 7.0f, thm.active_tint);
            r.stroke_rounded_rect(card, 7.0f, thm.accent, 1.5f);
        } else {
            r.draw_elevation_shadow(card, 6.0f, 1, dark_ui);
            r.draw_page_thumbnail(pi.id, card);
            if (is_current) {
                r.stroke_rounded_rect({card.x - 1.5f, card.y - 1.5f, card.w + 3.0f, card.h + 3.0f}, 7.0f, thm.accent, 2.2f);
            } else if (is_hovered) {
                r.stroke_rounded_rect(card, 6.0f, {thm.accent.r, thm.accent.g, thm.accent.b, 0.55f}, 1.5f);
            } else {
                r.stroke_rounded_rect(card, 6.0f, thm.card_border, 1.0f);
            }

            if (is_hovered) {
                const RectF dup_btn{card.right() - (n > 1 ? 52.0f : 26.0f), card.y + 6.0f, 22.0f, 22.0f};
                r.fill_rounded_rect(dup_btn, 5.0f, dup_btn.contains(hover_sx_, hover_sy_) ? thm.hover_bg : thm.card_bg);
                r.stroke_rounded_rect(dup_btn, 5.0f, thm.card_border, 0.8f);
                r.draw_icon(ToolbarIcon::Duplicate, {dup_btn.x + 3.5f, dup_btn.y + 3.5f, 15.0f, 15.0f}, thm.text_primary, false);

                if (n > 1) {
                    const RectF del_btn{card.right() - 26.0f, card.y + 6.0f, 22.0f, 22.0f};
                    const bool del_hov = del_btn.contains(hover_sx_, hover_sy_);
                    r.fill_rounded_rect(del_btn, 5.0f, del_hov ? ColorF{thm.danger.r, thm.danger.g, thm.danger.b, 0.22f} : thm.card_bg);
                    r.stroke_rounded_rect(del_btn, 5.0f, thm.card_border, 0.8f);
                    r.draw_icon(ToolbarIcon::Trash, {del_btn.x + 3.5f, del_btn.y + 3.5f, 15.0f, 15.0f},
                        del_hov ? thm.danger : thm.text_primary, del_hov);
                }
            }
        }

        char pnum[16]{};
        std::snprintf(pnum, sizeof(pnum), "%zu", i + 1);
        r.draw_text(
            pnum,
            {card.x, card.bottom() + 2.0f, card.w, kCardLabelH},
            11.5f,
            is_current ? thm.accent : thm.text_secondary,
            is_current,
            1
        );
    }

    if (sidebar_dragging_ && sidebar_pressed_idx_ >= 0 && static_cast<size_t>(sidebar_pressed_idx_) < n) {
        if (sidebar_drop_target_ >= 0) {
            const float stride = 192.0f + kCardLabelH + kCardGapY;
            const float bar_y = top + kHeaderH + 4.0f + static_cast<float>(sidebar_drop_target_) * stride - sidebar_scroll_y_;
            const float x0 = hdr_x + 14.0f;
            const float x1 = sidebar_visual_w_ - 14.0f;
            r.draw_line(x0, bar_y, x1, bar_y, thm.accent, 3.0f, false);
            r.fill_circle(x0, bar_y, 4.0f, thm.accent);
            r.fill_circle(x1, bar_y, 4.0f, thm.accent);
        }

        SnPageInfo pi{};
        if (sn_doc_get_page_info(engine_, static_cast<size_t>(sidebar_pressed_idx_), &pi)) {
            const float w = kSidebarFullWidth - kCardPadX * 2.0f;
            const float h = 192.0f;
            const RectF floating{hdr_x + kCardPadX, sidebar_drag_cur_y_ - h * 0.5f, w, h};
            r.draw_elevation_shadow(floating, 7.0f, 2, dark_ui);
            r.draw_page_thumbnail(pi.id, floating);
            r.stroke_rounded_rect(floating, 7.0f, thm.accent, 2.2f);
        }
    }

    r.pop_clip();

    // Footer "+ Add Page" Apple pill button
    const RectF footer{hdr_x, viewport_h_ - kFooterH, kSidebarFullWidth, kFooterH};
    r.fill_rect(footer, thm.sidebar_bg);
    r.draw_line(hdr_x, footer.y + 0.5f, sidebar_visual_w_, footer.y + 0.5f, thm.divider, 1.0f, false);
    const RectF add_btn = sidebar_add_btn_rect();
    const bool add_hov = add_btn.contains(hover_sx_, hover_sy_);
    r.fill_rounded_rect(add_btn, 8.0f, add_hov ? thm.accent_hover : thm.accent);
    r.draw_text(tr(vi, "+ Add Page", "+ Thêm trang"), add_btn, 12.2f, {1.0f, 1.0f, 1.0f, 1.0f}, true, 1);

    r.pop_clip();
}

bool SwiftNoteApp::handle_sidebar_down(float sx, float sy) {
    if (!engine_) return false;
    const float top = top_chrome_clearance();
    if (sy < top) return false;
    sidebar_vel_y_ = 0.0f;
    if (sidebar_add_btn_rect().contains(sx, sy)) {
        action_add_page();
        return true;
    }

    // Header segmented tab click (Pages | Outline) when PDF bookmarks exist
    if (!doc_outline_.empty() && sy >= top && sy < top + kHeaderH) {
        const float hdr_x = sidebar_visual_w_ - kSidebarFullWidth;
        const float mid_x = hdr_x + kSidebarFullWidth * 0.5f;
        sidebar_show_outline_ = (sx >= mid_x);
        return true;
    }

    const float list_top = top + kHeaderH;
    const float list_bot = viewport_h_ - kFooterH;
    if (sy < list_top || sy > list_bot) return true;

    if (!doc_outline_.empty() && sidebar_show_outline_) {
        constexpr float kRowH = 30.0f;
        const float rel = sy - (list_top + 8.0f) + sidebar_outline_scroll_y_;
        const int32_t idx = static_cast<int32_t>(std::floor(rel / kRowH));
        if (idx >= 0 && static_cast<size_t>(idx) < doc_outline_.size()) {
            scroll_to_page_smooth(doc_outline_[static_cast<size_t>(idx)].page_index);
        }
        return true;
    }

    const size_t n = sn_doc_page_count(engine_);
    for (size_t i = 0; i < n; ++i) {
        const RectF card = sidebar_card_rect(i);
        if (!card.contains(sx, sy)) continue;

        const RectF dup_btn{card.right() - (n > 1 ? 52.0f : 26.0f), card.y + 6.0f, 22.0f, 22.0f};
        if (dup_btn.contains(sx, sy)) {
            action_duplicate_page(i);
            return true;
        }
        if (n > 1) {
            const RectF del_btn{card.right() - 26.0f, card.y + 6.0f, 22.0f, 22.0f};
            if (del_btn.contains(sx, sy)) {
                action_delete_page(i);
                return true;
            }
        }

        sidebar_pressed_idx_ = static_cast<int32_t>(i);
        sidebar_dragging_ = false;
        sidebar_bg_panning_ = false;
        sidebar_drag_start_y_ = sy;
        sidebar_drag_cur_y_ = sy;
        sidebar_drop_target_ = static_cast<int32_t>(i);
        return true;
    }

    // Pressed inside Sidebar list on empty background/margin/gaps NOT hitting a page thumbnail:
    // enable smooth kinetic drag-to-scroll of the page preview list!
    sidebar_pressed_idx_ = -1;
    sidebar_dragging_ = false;
    sidebar_bg_panning_ = true;
    sidebar_pan_last_y_ = sy;
    sidebar_pan_last_ms_ = host_.now_ms ? host_.now_ms() : 0;
    return true;
}

bool SwiftNoteApp::handle_sidebar_move(float /*sx*/, float sy) {
    if (!engine_) return false;
    if (sidebar_bg_panning_) {
        const float dy = sy - sidebar_pan_last_y_;
        sidebar_scroll_y_ -= dy;
        clamp_sidebar_scroll();
        const uint64_t now = host_.now_ms ? host_.now_ms() : 0;
        const float dt = (now > sidebar_pan_last_ms_)
            ? clamp_f(static_cast<float>(now - sidebar_pan_last_ms_) / 1000.0f, 0.004f, 0.08f)
            : 0.016f;
        sidebar_vel_y_ = sidebar_vel_y_ * 0.45f + (-dy / dt) * 0.55f;
        sidebar_pan_last_y_ = sy;
        sidebar_pan_last_ms_ = now;
        return true;
    }
    if (sidebar_pressed_idx_ < 0) return false;
    const float top = top_chrome_clearance();
    sidebar_drag_cur_y_ = sy;
    if (!sidebar_dragging_ && std::abs(sy - sidebar_drag_start_y_) >= 7.0f) {
        sidebar_dragging_ = true;
    }
    if (sidebar_dragging_) {
        const size_t n = sn_doc_page_count(engine_);
        const float stride = 192.0f + kCardLabelH + kCardGapY;
        const float rel_y = sy - (top + kHeaderH + 10.0f) + sidebar_scroll_y_;
        int32_t slot = static_cast<int32_t>(std::round(rel_y / stride));
        sidebar_drop_target_ = std::clamp<int32_t>(slot, 0, static_cast<int32_t>(n));

        if (sy < top + kHeaderH + 28.0f) {
            sidebar_scroll_y_ -= 8.0f;
            clamp_sidebar_scroll();
        } else if (sy > viewport_h_ - kFooterH - 28.0f) {
            sidebar_scroll_y_ += 8.0f;
            clamp_sidebar_scroll();
        }
        return true;
    }
    return false;
}

bool SwiftNoteApp::handle_sidebar_up(float /*sx*/, float /*sy*/) {
    if (sidebar_bg_panning_) {
        sidebar_bg_panning_ = false;
        const uint64_t now = host_.now_ms ? host_.now_ms() : 0;
        if (now > sidebar_pan_last_ms_ + 80) {
            sidebar_vel_y_ = 0.0f;
        }
        return true;
    }
    const int32_t pressed = sidebar_pressed_idx_;
    const bool was_drag = sidebar_dragging_;
    const int32_t drop_slot = sidebar_drop_target_;

    sidebar_pressed_idx_ = -1;
    sidebar_dragging_ = false;
    sidebar_drop_target_ = -1;

    if (pressed < 0 || !engine_) return false;

    if (!was_drag) {
        scroll_to_page_smooth(static_cast<size_t>(pressed));
        return true;
    }

    const size_t n = sn_doc_page_count(engine_);
    if (n > 1 && drop_slot >= 0) {
        int32_t target_idx = drop_slot;
        if (target_idx > pressed) target_idx -= 1;
        target_idx = std::clamp<int32_t>(target_idx, 0, static_cast<int32_t>(n) - 1);
        if (target_idx != pressed && sn_doc_move_page(engine_, static_cast<size_t>(pressed), static_cast<size_t>(target_idx))) {
            scroll_to_page_smooth(static_cast<size_t>(target_idx));
            sync_window_title();
        }
    }
    return true;
}

bool SwiftNoteApp::handle_sidebar_wheel(float delta_y) {
    if (!doc_outline_.empty() && sidebar_show_outline_) {
        const float view_h = std::max(60.0f, viewport_h_ - top_chrome_clearance() - kHeaderH - kFooterH);
        const float max_scroll = std::max(0.0f, static_cast<float>(doc_outline_.size()) * 30.0f + 16.0f - view_h);
        sidebar_outline_scroll_y_ = clamp_f(sidebar_outline_scroll_y_ - delta_y * 42.0f, 0.0f, max_scroll);
        return true;
    }
    sidebar_vel_y_ -= delta_y * 460.0f;
    return true;
}

} // namespace swiftnote
