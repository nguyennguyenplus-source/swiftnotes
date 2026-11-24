use std::cell::Cell;
use std::rc::Rc;

use gtk4::prelude::*;
use gtk4::{
    gdk, glib, Align, Box as GtkBox, Button, CheckButton, CssProvider, Label, MenuButton,
    Orientation, Popover, Scale, Separator, Switch, ToggleButton,
};
use libadwaita as adw;
use swiftnote_core::{
    ActiveTool, BrushKind, BrushStyle, Color, EraserMode, EraserSize, InkMode, InputMode,
    PaperTemplate, ScreenPoint, StabilizerPreset,
};

use crate::canvas::InkCanvas;
use crate::state::{SharedState, UiSnapshot};

const PALETTE: &[(&str, Color)] = &[
    ("Ink Black", Color::BLACK),
    ("Swift Blue", Color::BLUE),
    ("Crimson Red", Color::RED),
    ("Forest Green", Color::GREEN),
    ("Royal Purple", Color::rgb(0x6A, 0x1B, 0x9A)),
    ("Amber Orange", Color::rgb(0xE6, 0x51, 0x00)),
    ("Ocean Teal", Color::rgb(0x00, 0x79, 0x6B)),
    ("Sky Blue", Color::rgb(0x02, 0x88, 0xD1)),
    ("Yellow HL", Color::HIGHLIGHTER_YELLOW),
    ("Pink HL", Color::rgba(0xFF, 0x80, 0xAB, 0x90)),
    ("Green HL", Color::rgba(0x69, 0xF0, 0xAE, 0x90)),
    ("Cyan HL", Color::rgba(0x40, 0xC4, 0xFF, 0x90)),
    ("Graphite", Color::PENCIL_GRAPHITE),
    ("Slate Gray", Color::rgb(0x64, 0x74, 0x8B)),
    ("Chalk Yellow", Color::rgb(0xFD, 0xE0, 0x47)),
    ("Chalk White", Color::WHITE),
];

/// Handles returned to the window for top HeaderBar, bottom StatusBar, and live file triggers.
pub struct ChromeWidgets {
    pub header: adw::HeaderBar,
    pub status_bar: GtkBox,
    pub open_btn: Button,
    pub save_btn: Button,
    pub fullscreen_btn: Button,
}

fn update_dynamic_swatch_css(provider: &CssProvider, pen_slots: &[BrushStyle]) {
    let mut css = String::with_capacity(1024);
    for (i, slot) in pen_slots.iter().enumerate() {
        let fg = if slot.color.is_dark() {
            "#ffffff"
        } else {
            "#111827"
        };
        css.push_str(&format!(
            ".pen-dot-{i} {{ background-color: rgb({}, {}, {}); color: {fg}; }}\n",
            slot.color.r, slot.color.g, slot.color.b
        ));
    }
    for (i, &(_, color)) in PALETTE.iter().enumerate() {
        css.push_str(&format!(
            ".pal-swatch-{i} {{ background-color: rgb({}, {}, {}); }}\n",
            color.r, color.g, color.b
        ));
    }
    provider.load_from_string(&css);
}

fn brush_glyph(kind: BrushKind) -> &'static str {
    match kind {
        BrushKind::Pen => "",
        BrushKind::Pencil => "✎",
        BrushKind::Calligraphy { .. } => "✒",
        BrushKind::HighlighterRound | BrushKind::HighlighterSquare => "▮",
    }
}

/// Builds the Scrble Ink-inspired HeaderBar + subtle bottom StatusBar and binds all live syncing.
pub fn build_chrome(
    state: SharedState,
    canvas: &InkCanvas,
    window: &adw::ApplicationWindow,
) -> ChromeWidgets {
    let header = adw::HeaderBar::new();
    let syncing = Rc::new(Cell::new(false));

    // === Left: New / Open / Save / Undo / Redo ===
    let new_btn = Button::from_icon_name("document-new-symbolic");
    new_btn.set_tooltip_text(Some("New Note (Ctrl+N)"));
    {
        let st = state.clone();
        let c = canvas.clone();
        new_btn.connect_clicked(move |_| {
            st.borrow_mut().new_document();
            c.queue_draw();
        });
    }

    let open_btn = Button::from_icon_name("document-open-symbolic");
    open_btn.set_tooltip_text(Some("Open Swift Note PNG (Ctrl+O)"));

    let save_btn = Button::from_icon_name("document-save-symbolic");
    save_btn.set_tooltip_text(Some("Save Note as Editable PNG (Ctrl+S)"));

    let undo_btn = Button::from_icon_name("edit-undo-symbolic");
    undo_btn.set_tooltip_text(Some("Undo (Ctrl+Z)"));
    undo_btn.set_sensitive(false);
    {
        let st = state.clone();
        let c = canvas.clone();
        undo_btn.connect_clicked(move |_| {
            if st.borrow_mut().undo() {
                c.queue_draw();
            }
        });
    }

    let redo_btn = Button::from_icon_name("edit-redo-symbolic");
    redo_btn.set_tooltip_text(Some("Redo (Ctrl+Y)"));
    redo_btn.set_sensitive(false);
    {
        let st = state.clone();
        let c = canvas.clone();
        redo_btn.connect_clicked(move |_| {
            if st.borrow_mut().redo() {
                c.queue_draw();
            }
        });
    }

    header.pack_start(&new_btn);
    header.pack_start(&open_btn);
    header.pack_start(&save_btn);
    header.pack_start(&Separator::new(Orientation::Vertical));
    header.pack_start(&undo_btn);
    header.pack_start(&redo_btn);

    // Dynamic CSS provider for live pen swatch & palette colors (modern GTK 4.14 display API)
    let swatch_provider = CssProvider::new();
    if let Some(display) = gdk::Display::default() {
        gtk4::style_context_add_provider_for_display(
            &display,
            &swatch_provider,
            gtk4::STYLE_PROVIDER_PRIORITY_USER,
        );
    }

    // === Center: Scrble Ink Visual Pen Swatches + Ink-to-Shape + Eraser + Laser ===
    let pen_row = GtkBox::new(Orientation::Horizontal, 4);
    let initial_slots = state.borrow().tool.pen_slots().to_vec();
    update_dynamic_swatch_css(&swatch_provider, &initial_slots);
    let mut pen_buttons: Vec<ToggleButton> = Vec::with_capacity(initial_slots.len());
    let mut pen_dot_labels: Vec<Label> = Vec::with_capacity(initial_slots.len());

    for (idx, slot) in initial_slots.iter().enumerate() {
        let dot = Label::new(Some(brush_glyph(slot.kind)));
        dot.add_css_class("pen-swatch-dot");
        dot.add_css_class(&format!("pen-dot-{idx}"));

        let btn = ToggleButton::new();
        btn.set_child(Some(&dot));
        btn.add_css_class("pen-slot-btn");
        btn.set_active(idx == 0);
        btn.set_tooltip_text(Some("Select Pen Slot (Shortcut: I)"));

        pen_buttons.push(btn.clone());
        pen_dot_labels.push(dot);
        pen_row.append(&btn);
    }

    let (brush_popover, width_scale) = build_brush_popover(state.clone(), canvas, syncing.clone());
    let brush_menu_btn = MenuButton::new();
    brush_menu_btn.set_icon_name("color-select-symbolic");
    brush_menu_btn.set_tooltip_text(Some("Customize Active Pen (Type, Width, Colors)"));
    brush_menu_btn.set_popover(Some(&brush_popover));

    let shape_toggle = ToggleButton::with_label("Shape");
    shape_toggle.add_css_class("tool-pill-btn");
    shape_toggle.set_tooltip_text(Some(
        "Ink-to-Shape & Line (G) — or hold Shift for straight line",
    ));
    {
        let st = state.clone();
        let guard = syncing.clone();
        shape_toggle.connect_toggled(move |b| {
            if guard.get() {
                return;
            }
            let mut s = st.borrow_mut();
            s.tool.ink_mode = if b.is_active() {
                InkMode::InkToShapeAndLine
            } else {
                InkMode::Freehand
            };
            s.notify_ui_changed();
        });
    }

    let eraser_btn = ToggleButton::with_label("Eraser");
    eraser_btn.add_css_class("tool-pill-btn");
    eraser_btn.set_tooltip_text(Some("Eraser (E)"));

    let eraser_menu_btn = MenuButton::new();
    eraser_menu_btn.set_icon_name("pan-down-symbolic");
    eraser_menu_btn.set_tooltip_text(Some("Eraser Mode & Back to Pen"));
    eraser_menu_btn.set_popover(Some(&build_eraser_popover(state.clone(), canvas)));

    let laser_btn = ToggleButton::with_label("Laser");
    laser_btn.add_css_class("tool-pill-btn");
    laser_btn.set_tooltip_text(Some("View & Laser Pointer (V)"));

    let tools_bar = GtkBox::new(Orientation::Horizontal, 6);
    tools_bar.append(&pen_row);
    tools_bar.append(&brush_menu_btn);
    tools_bar.append(&shape_toggle);
    tools_bar.append(&Separator::new(Orientation::Vertical));
    tools_bar.append(&eraser_btn);
    tools_bar.append(&eraser_menu_btn);
    tools_bar.append(&Separator::new(Orientation::Vertical));
    tools_bar.append(&laser_btn);
    header.set_title_widget(Some(&tools_bar));

    // === Right: Paper, Input & Stabilizer Settings ===
    let settings_btn = MenuButton::new();
    settings_btn.set_icon_name("emblem-system-symbolic");
    settings_btn.set_tooltip_text(Some(
        "Paper Template, Background, Input & Xournal++ Stabilizer",
    ));
    settings_btn.set_popover(Some(&build_paper_and_input_popover(state.clone(), canvas)));
    header.pack_end(&settings_btn);

    // === Bottom Subtle Status Bar (Page X/Y, Tool & Stabilizer badge, Live Zoom %, Fullscreen) ===
    let status_bar = GtkBox::new(Orientation::Horizontal, 10);
    status_bar.add_css_class("swiftnote-statusbar");

    let page_label = Label::new(Some("Page 1 / 1"));
    page_label.add_css_class("status-badge");

    let add_page_btn = Button::with_label("+ Page");
    add_page_btn.add_css_class("flat");
    add_page_btn.set_tooltip_text(Some("Append New Page"));
    {
        let st = state.clone();
        let c = canvas.clone();
        add_page_btn.connect_clicked(move |_| {
            st.borrow_mut().add_page();
            c.queue_draw();
        });
    }

    let info_label = Label::new(Some(
        "Freehand · Stabilizer: Light · Right/Middle/Space to Pan",
    ));
    info_label.set_hexpand(true);
    info_label.set_halign(Align::Center);
    info_label.add_css_class("status-badge");

    let zoom_out = Button::from_icon_name("zoom-out-symbolic");
    zoom_out.add_css_class("flat");
    zoom_out.set_tooltip_text(Some("Zoom Out (Ctrl+-)"));
    {
        let st = state.clone();
        let c = canvas.clone();
        zoom_out.connect_clicked(move |_| {
            let anchor = ScreenPoint::new(f64::from(c.width()) * 0.5, f64::from(c.height()) * 0.5);
            {
                let mut s = st.borrow_mut();
                s.viewport.zoom_at(anchor, 1.0 / 1.25);
                s.notify_ui_changed();
            }
            c.queue_draw();
        });
    }

    let zoom_reset = Button::with_label("100%");
    zoom_reset.add_css_class("flat");
    zoom_reset.set_tooltip_text(Some("Reset Zoom (Ctrl+0)"));
    {
        let st = state.clone();
        let c = canvas.clone();
        zoom_reset.connect_clicked(move |_| {
            let anchor = ScreenPoint::new(f64::from(c.width()) * 0.5, f64::from(c.height()) * 0.5);
            {
                let mut s = st.borrow_mut();
                s.viewport.set_zoom_at(anchor, 1.0);
                s.notify_ui_changed();
            }
            c.queue_draw();
        });
    }

    let zoom_in = Button::from_icon_name("zoom-in-symbolic");
    zoom_in.add_css_class("flat");
    zoom_in.set_tooltip_text(Some("Zoom In (Ctrl++)"));
    {
        let st = state.clone();
        let c = canvas.clone();
        zoom_in.connect_clicked(move |_| {
            let anchor = ScreenPoint::new(f64::from(c.width()) * 0.5, f64::from(c.height()) * 0.5);
            {
                let mut s = st.borrow_mut();
                s.viewport.zoom_at(anchor, 1.25);
                s.notify_ui_changed();
            }
            c.queue_draw();
        });
    }

    let fullscreen_btn = Button::from_icon_name("view-fullscreen-symbolic");
    fullscreen_btn.add_css_class("flat");
    fullscreen_btn.set_tooltip_text(Some("Toggle Fullscreen (F11)"));

    status_bar.append(&page_label);
    status_bar.append(&add_page_btn);
    status_bar.append(&info_label);
    status_bar.append(&zoom_out);
    status_bar.append(&zoom_reset);
    status_bar.append(&zoom_in);
    status_bar.append(&fullscreen_btn);

    // === Single Value-Driven UI Synchronization Closure (zero RefCell re-borrow possible!) ===
    let sync_ui: Rc<dyn Fn(UiSnapshot)> = {
        let pens = pen_buttons.clone();
        let dots = pen_dot_labels.clone();
        let prov = swatch_provider;
        let eraser = eraser_btn.clone();
        let laser = laser_btn.clone();
        let shape_btn = shape_toggle.clone();
        let undo = undo_btn.clone();
        let redo = redo_btn.clone();
        let page_lbl = page_label.clone();
        let info_lbl = info_label.clone();
        let zoom_btn = zoom_reset.clone();
        let width_sc = width_scale.clone();
        let guard = syncing.clone();
        let win_weak = window.downgrade();

        Rc::new(move |snap: UiSnapshot| {
            guard.set(true);

            // Sync pen slot swatch colors & glyphs
            update_dynamic_swatch_css(&prov, &snap.pen_slots);
            for (i, slot) in snap.pen_slots.iter().enumerate() {
                if let Some(dot) = dots.get(i) {
                    dot.set_text(brush_glyph(slot.kind));
                }
            }

            match snap.active_tool {
                ActiveTool::Pen { slot_index } => {
                    for (i, b) in pens.iter().enumerate() {
                        b.set_active(i == slot_index);
                    }
                    eraser.set_active(false);
                    laser.set_active(false);
                    if let Some(style) = snap.pen_slots.get(slot_index) {
                        width_sc.set_value(f64::from(style.width));
                    }
                }
                ActiveTool::Eraser { .. } => {
                    for b in &pens {
                        b.set_active(false);
                    }
                    eraser.set_active(true);
                    laser.set_active(false);
                }
                ActiveTool::LaserPointer => {
                    for b in &pens {
                        b.set_active(false);
                    }
                    eraser.set_active(false);
                    laser.set_active(true);
                }
            }

            shape_btn.set_active(snap.ink_mode == InkMode::InkToShapeAndLine);
            undo.set_sensitive(snap.can_undo);
            redo.set_sensitive(snap.can_redo);
            zoom_btn.set_label(&format!("{}%", snap.zoom_percent));
            page_lbl.set_text(&format!(
                "Page {} / {}",
                snap.current_page_one_based, snap.page_count
            ));

            let mode_text = match snap.ink_mode {
                InkMode::Freehand => "Freehand",
                InkMode::InkToShapeAndLine => "Ink-to-Shape",
            };
            let stab_text = match snap.stabilizer {
                StabilizerPreset::Off => "Off",
                StabilizerPreset::Light => "Light",
                StabilizerPreset::Medium => "Medium",
                StabilizerPreset::Strong => "Strong",
            };
            let dirty_mark = if snap.has_unsaved_changes { " •" } else { "" };
            if let Some(win) = win_weak.upgrade() {
                win.set_title(Some(&format!("{}{} — Swift Note", snap.title, dirty_mark)));
            }
            info_lbl.set_text(&format!(
                "{}{}  |  {} · Stabilizer: {} · Hold Shift = Line · Right/Space = Pan",
                snap.title, dirty_mark, mode_text, stab_text
            ));

            guard.set(false);
        })
    };

    // Wire pen slot buttons
    for (idx, btn) in pen_buttons.iter().enumerate() {
        let st = state.clone();
        let c = canvas.clone();
        let guard = syncing.clone();
        btn.connect_toggled(move |b| {
            if guard.get() {
                return;
            }
            if !b.is_active() {
                // Prevent GTK from leaving ALL tools unhighlighted when clicking the active pen.
                st.borrow().notify_ui_changed();
                return;
            }
            {
                let mut s = st.borrow_mut();
                let _ = s.tool.select_pen_slot(idx);
                s.notify_ui_changed();
            }
            c.queue_draw();
        });
    }

    // Wire Eraser toggle
    {
        let st = state.clone();
        let c = canvas.clone();
        let guard = syncing.clone();
        eraser_btn.connect_toggled(move |b| {
            if guard.get() {
                return;
            }
            {
                let mut s = st.borrow_mut();
                if b.is_active() {
                    s.tool.select_last_eraser();
                } else {
                    s.tool.select_last_pen();
                }
                s.notify_ui_changed();
            }
            c.queue_draw();
        });
    }

    // Wire Laser Pointer toggle
    {
        let st = state.clone();
        let c = canvas.clone();
        let guard = syncing.clone();
        laser_btn.connect_toggled(move |b| {
            if guard.get() {
                return;
            }
            {
                let mut s = st.borrow_mut();
                if b.is_active() {
                    s.tool.select_laser_pointer();
                } else {
                    s.tool.select_last_pen();
                }
                s.notify_ui_changed();
            }
            c.queue_draw();
        });
    }

    // Wire deferred GLib main-loop UI sync trigger:
    // Guarantees GTK widget mutations (set_active, set_value, etc.) ALWAYS execute AFTER all
    // RefCell<EditorState> borrows have dropped — making RefCell re-entrant borrow panics
    // structurally impossible!
    {
        let sync = sync_ui.clone();
        let st_weak = Rc::downgrade(&state);
        let scheduled = Rc::new(Cell::new(false));
        state.borrow_mut().set_ui_sync_trigger(move || {
            if scheduled.replace(true) {
                return;
            }
            let flag = scheduled.clone();
            let weak = st_weak.clone();
            let cb = sync.clone();
            glib::idle_add_local_once(move || {
                flag.set(false);
                let Some(rc) = weak.upgrade() else {
                    return;
                };
                let snap = rc.borrow().ui_snapshot();
                cb(snap);
            });
        });
        let initial = state.borrow().ui_snapshot();
        sync_ui(initial);
    }

    ChromeWidgets {
        header,
        status_bar,
        open_btn,
        save_btn,
        fullscreen_btn,
    }
}

fn build_brush_popover(
    state: SharedState,
    canvas: &InkCanvas,
    syncing: Rc<Cell<bool>>,
) -> (Popover, Scale) {
    let pop = Popover::new();
    let root = GtkBox::new(Orientation::Vertical, 10);
    root.set_margin_top(12);
    root.set_margin_bottom(12);
    root.set_margin_start(12);
    root.set_margin_end(12);

    let kind_label = Label::new(Some("Brush Type"));
    kind_label.set_halign(Align::Start);
    root.append(&kind_label);

    let kinds_box = GtkBox::new(Orientation::Horizontal, 4);
    let kinds: &[(&str, BrushKind)] = &[
        ("Pen", BrushKind::Pen),
        ("Pencil", BrushKind::Pencil),
        (
            "Calligraphy",
            BrushKind::Calligraphy {
                nib_angle_rad: BrushKind::DEFAULT_CALLIGRAPHY_ANGLE,
            },
        ),
        ("HL Round", BrushKind::HighlighterRound),
        ("HL Square", BrushKind::HighlighterSquare),
    ];
    for &(name, kind) in kinds {
        let btn = Button::with_label(name);
        let st = state.clone();
        let c = canvas.clone();
        btn.connect_clicked(move |_| {
            {
                let mut s = st.borrow_mut();
                let slot = s.tool.last_pen_slot();
                let mut style = s.tool.current_pen_style();
                style.kind = kind;
                if kind.is_highlighter() && style.width < 12.0 {
                    style.width = 20.0;
                } else if !kind.is_highlighter() && style.width > 16.0 {
                    style.width = 3.0;
                }
                let _ = s.tool.update_pen_slot(slot, style);
                let _ = s.tool.select_pen_slot(slot);
                s.notify_ui_changed();
            }
            c.queue_draw();
        });
        kinds_box.append(&btn);
    }
    root.append(&kinds_box);

    let width_label = Label::new(Some("Stroke Size"));
    width_label.set_halign(Align::Start);
    root.append(&width_label);

    let width_scale = Scale::with_range(Orientation::Horizontal, 1.0, 40.0, 0.5);
    width_scale.set_value(2.8);
    width_scale.set_draw_value(true);
    {
        let st = state.clone();
        let c = canvas.clone();
        let guard = syncing;
        width_scale.connect_value_changed(move |sc| {
            if guard.get() {
                return;
            }
            {
                let mut s = st.borrow_mut();
                let slot = s.tool.last_pen_slot();
                let mut style = s.tool.current_pen_style();
                style.width = sc.value() as f32;
                let _ = s.tool.update_pen_slot(slot, style);
                if !matches!(s.tool.active(), ActiveTool::Pen { slot_index } if slot_index == slot)
                {
                    let _ = s.tool.select_pen_slot(slot);
                    s.notify_ui_changed();
                }
            }
            c.queue_draw();
        });
    }
    root.append(&width_scale);

    let color_label = Label::new(Some("Color Palette"));
    color_label.set_halign(Align::Start);
    root.append(&color_label);

    // 4x4 grid of real circular visual color swatches (Scrble Ink style!)
    let grid = gtk4::Grid::new();
    grid.set_row_spacing(6);
    grid.set_column_spacing(6);
    for (i, &(name, color)) in PALETTE.iter().enumerate() {
        let btn = Button::new();
        btn.add_css_class("palette-swatch-btn");
        btn.add_css_class(&format!("pal-swatch-{i}"));
        btn.set_tooltip_text(Some(name));

        let st = state.clone();
        let c = canvas.clone();
        btn.connect_clicked(move |_| {
            {
                let mut s = st.borrow_mut();
                let slot = s.tool.last_pen_slot();
                let mut style: BrushStyle = s.tool.current_pen_style();
                style.color = color;
                let _ = s.tool.update_pen_slot(slot, style);
                let _ = s.tool.select_pen_slot(slot);
                s.notify_ui_changed();
            }
            c.queue_draw();
        });
        grid.attach(&btn, (i % 4) as i32, (i / 4) as i32, 1, 1);
    }
    root.append(&grid);

    pop.set_child(Some(&root));
    (pop, width_scale)
}

fn build_eraser_popover(state: SharedState, canvas: &InkCanvas) -> Popover {
    let pop = Popover::new();
    let root = GtkBox::new(Orientation::Vertical, 6);
    root.set_margin_top(10);
    root.set_margin_bottom(10);
    root.set_margin_start(10);
    root.set_margin_end(10);

    let modes: &[(&str, EraserMode)] = &[
        ("Stroke Eraser (Whole Stroke)", EraserMode::Stroke),
        (
            "Segment Eraser — Small",
            EraserMode::Segment(EraserSize::Small),
        ),
        (
            "Segment Eraser — Medium",
            EraserMode::Segment(EraserSize::Medium),
        ),
        (
            "Segment Eraser — Large",
            EraserMode::Segment(EraserSize::Large),
        ),
    ];

    let mut group_head: Option<CheckButton> = None;
    for &(label, mode) in modes {
        let radio = CheckButton::with_label(label);
        if let Some(ref head) = group_head {
            radio.set_group(Some(head));
        } else {
            group_head = Some(radio.clone());
        }
        if mode == EraserMode::Segment(EraserSize::Medium) {
            radio.set_active(true);
        }
        let st = state.clone();
        let c = canvas.clone();
        radio.connect_toggled(move |r| {
            if !r.is_active() {
                return;
            }
            {
                let mut s = st.borrow_mut();
                s.tool.select_eraser(mode);
                s.notify_ui_changed();
            }
            c.queue_draw();
        });
        root.append(&radio);
    }

    root.append(&Separator::new(Orientation::Horizontal));

    let b2p_row = GtkBox::new(Orientation::Horizontal, 12);
    let b2p_lbl = Label::new(Some("Back to Pen after each erase"));
    let b2p_sw = Switch::new();
    b2p_sw.set_active(false);
    {
        let st = state;
        b2p_sw.connect_state_set(move |_, active| {
            st.borrow_mut().tool.back_to_pen_after_erase = active;
            gtk4::glib::Propagation::Proceed
        });
    }
    b2p_row.append(&b2p_lbl);
    b2p_row.append(&b2p_sw);
    root.append(&b2p_row);

    pop.set_child(Some(&root));
    pop
}

fn build_paper_and_input_popover(state: SharedState, canvas: &InkCanvas) -> Popover {
    let pop = Popover::new();
    let root = GtkBox::new(Orientation::Vertical, 8);
    root.set_margin_top(10);
    root.set_margin_bottom(10);
    root.set_margin_start(10);
    root.set_margin_end(10);

    let t_lbl = Label::new(Some("Paper Template"));
    t_lbl.set_halign(Align::Start);
    root.append(&t_lbl);

    let t_box = GtkBox::new(Orientation::Horizontal, 4);
    let templates: &[(&str, PaperTemplate)] = &[
        ("Blank", PaperTemplate::Blank),
        ("Ruled", PaperTemplate::Ruled { spacing_px: 32.0 }),
        ("Math Grid", PaperTemplate::MathGrid { spacing_px: 28.0 }),
        ("Dotted", PaperTemplate::Dotted { spacing_px: 28.0 }),
    ];
    for &(name, tpl) in templates {
        let btn = Button::with_label(name);
        let st = state.clone();
        let c = canvas.clone();
        btn.connect_clicked(move |_| {
            st.borrow_mut().set_all_pages_template(tpl);
            c.queue_draw();
        });
        t_box.append(&btn);
    }
    root.append(&t_box);

    let bg_lbl = Label::new(Some("Paper Background"));
    bg_lbl.set_halign(Align::Start);
    root.append(&bg_lbl);

    let bg_box = GtkBox::new(Orientation::Horizontal, 4);
    let bgs: &[(&str, Color)] = &[
        ("White", Color::WHITE),
        ("Cream", Color::PAPER_CREAM),
        ("Black Paper", Color::PAPER_BLACK),
    ];
    for &(name, col) in bgs {
        let btn = Button::with_label(name);
        let st = state.clone();
        let c = canvas.clone();
        btn.connect_clicked(move |_| {
            st.borrow_mut().set_all_pages_background(col);
            c.queue_draw();
        });
        bg_box.append(&btn);
    }
    root.append(&bg_box);

    root.append(&Separator::new(Orientation::Horizontal));

    let in_lbl = Label::new(Some("Input Mode"));
    in_lbl.set_halign(Align::Start);
    root.append(&in_lbl);

    let modes: &[(&str, InputMode)] = &[
        ("Touch / Mouse (Draw with all)", InputMode::TouchOrMouse),
        ("Digitizer Pen (Palm Rejection)", InputMode::DigitizerPen),
        (
            "Digitizer Pen (Ignore Pressure)",
            InputMode::DigitizerNoPressure,
        ),
    ];
    let mut head: Option<CheckButton> = None;
    for &(name, mode) in modes {
        let radio = CheckButton::with_label(name);
        if let Some(ref h) = head {
            radio.set_group(Some(h));
        } else {
            radio.set_active(true);
            head = Some(radio.clone());
        }
        let st = state.clone();
        radio.connect_toggled(move |r| {
            if r.is_active() {
                st.borrow_mut().tool.input_mode = mode;
            }
        });
        root.append(&radio);
    }

    root.append(&Separator::new(Orientation::Horizontal));

    let stab_lbl = Label::new(Some("Stroke Stabilizer (Xournal++ Engine)"));
    stab_lbl.set_halign(Align::Start);
    root.append(&stab_lbl);

    let stab_box = GtkBox::new(Orientation::Horizontal, 4);
    let presets: &[(&str, StabilizerPreset)] = &[
        ("Off", StabilizerPreset::Off),
        ("Light", StabilizerPreset::Light),
        ("Medium", StabilizerPreset::Medium),
        ("Strong", StabilizerPreset::Strong),
    ];
    let mut stab_head: Option<CheckButton> = None;
    for &(label, preset) in presets {
        let radio = CheckButton::with_label(label);
        if let Some(ref h) = stab_head {
            radio.set_group(Some(h));
        } else {
            stab_head = Some(radio.clone());
        }
        if preset == StabilizerPreset::Light {
            radio.set_active(true);
        }
        let st = state.clone();
        radio.connect_toggled(move |r| {
            if r.is_active() {
                let mut s = st.borrow_mut();
                s.smoother.set_preset(preset);
                s.notify_ui_changed();
            }
        });
        stab_box.append(&radio);
    }
    root.append(&stab_box);

    pop.set_child(Some(&root));
    pop
}
