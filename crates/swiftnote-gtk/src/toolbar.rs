use std::cell::Cell;
use std::rc::Rc;

use gtk4::prelude::*;
use gtk4::{
    Align, Box as GtkBox, Button, CheckButton, Label, MenuButton, Orientation, Popover, Scale,
    Separator, Switch, ToggleButton,
};
use libadwaita as adw;
use swiftnote_core::{
    ActiveTool, BrushKind, Color, EraserMode, EraserSize, InputMode, PaperTemplate, ScreenPoint,
    StabilizerPreset,
};

use crate::canvas::InkCanvas;
use crate::state::SharedState;

const PALETTE: &[(&str, Color)] = &[
    ("Black", Color::BLACK),
    ("Swift Blue", Color::BLUE),
    ("Red", Color::RED),
    ("Green", Color::GREEN),
    ("Purple", Color::rgb(0x6A, 0x1B, 0x9A)),
    ("Orange", Color::rgb(0xE6, 0x51, 0x00)),
    ("Teal", Color::rgb(0x00, 0x69, 0x5C)),
    ("Yellow HL", Color::HIGHLIGHTER_YELLOW),
    ("Pink HL", Color::rgba(0xFF, 0x80, 0xAB, 0x80)),
    ("Cyan HL", Color::rgba(0x40, 0xC4, 0xFF, 0x80)),
    ("Graphite", Color::PENCIL_GRAPHITE),
    ("White", Color::WHITE),
];

/// Builds the Scrble Ink-inspired HeaderBar and binds all live tool/paper/zoom controls.
pub fn build_header_bar(state: SharedState, canvas: &InkCanvas) -> adw::HeaderBar {
    let header = adw::HeaderBar::new();

    // Guard flag to prevent recursive toggle callbacks while syncing button states.
    let syncing = Rc::new(Cell::new(false));

    // === Left: Undo / Redo / Add Page ===
    let undo_btn = Button::from_icon_name("edit-undo-symbolic");
    undo_btn.set_tooltip_text(Some("Undo (Ctrl+Z)"));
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
    {
        let st = state.clone();
        let c = canvas.clone();
        redo_btn.connect_clicked(move |_| {
            if st.borrow_mut().redo() {
                c.queue_draw();
            }
        });
    }

    let add_page_btn = Button::from_icon_name("document-new-symbolic");
    add_page_btn.set_tooltip_text(Some("Add Page"));
    {
        let st = state.clone();
        let c = canvas.clone();
        add_page_btn.connect_clicked(move |_| {
            st.borrow_mut().add_page();
            c.queue_draw();
        });
    }

    header.pack_start(&undo_btn);
    header.pack_start(&redo_btn);
    header.pack_start(&add_page_btn);

    // === Center: Pen Slots + Brush Config Popover + Eraser ===
    let center_box = GtkBox::new(Orientation::Horizontal, 4);
    center_box.add_css_class("linked");

    let slot_labels = ["Pen 1", "Pen 2", "Pen 3", "HL", "Pencil"];
    let mut pen_buttons: Vec<ToggleButton> = Vec::with_capacity(slot_labels.len());

    for (idx, label) in slot_labels.iter().enumerate() {
        let btn = ToggleButton::with_label(label);
        btn.set_active(idx == 0);
        btn.set_tooltip_text(Some(&format!("Select {label} (Shortcut: I)")));
        pen_buttons.push(btn.clone());
        center_box.append(&btn);
    }

    let brush_menu_btn = MenuButton::new();
    brush_menu_btn.set_icon_name("document-edit-symbolic");
    brush_menu_btn.set_tooltip_text(Some("Customize Active Pen (Type, Width, Color)"));
    brush_menu_btn.set_popover(Some(&build_brush_popover(state.clone(), canvas)));

    let eraser_btn = ToggleButton::with_label("Eraser");
    eraser_btn.set_tooltip_text(Some("Eraser (Shortcut: E)"));

    let eraser_menu_btn = MenuButton::new();
    eraser_menu_btn.set_icon_name("pan-down-symbolic");
    eraser_menu_btn.set_tooltip_text(Some("Eraser Options & Back to Pen"));
    eraser_menu_btn.set_popover(Some(&build_eraser_popover(state.clone(), canvas)));

    let tools_bar = GtkBox::new(Orientation::Horizontal, 6);
    tools_bar.append(&center_box);
    tools_bar.append(&brush_menu_btn);
    tools_bar.append(&Separator::new(Orientation::Vertical));
    tools_bar.append(&eraser_btn);
    tools_bar.append(&eraser_menu_btn);
    header.set_title_widget(Some(&tools_bar));

    // Shared UI synchronization closure receiving `ActiveTool` by value so it NEVER re-borrows
    // `RefCell<EditorState>` while a mutable borrow is held.
    let sync_ui: Rc<dyn Fn(ActiveTool)> = {
        let pens = pen_buttons.clone();
        let eraser = eraser_btn.clone();
        let guard = syncing.clone();
        Rc::new(move |active: ActiveTool| {
            guard.set(true);
            match active {
                ActiveTool::Pen { slot_index } => {
                    for (i, b) in pens.iter().enumerate() {
                        b.set_active(i == slot_index);
                    }
                    eraser.set_active(false);
                }
                ActiveTool::Eraser { .. } => {
                    for b in &pens {
                        b.set_active(false);
                    }
                    eraser.set_active(true);
                }
            }
            guard.set(false);
        })
    };

    for (idx, btn) in pen_buttons.iter().enumerate() {
        let st = state.clone();
        let c = canvas.clone();
        let sync = sync_ui.clone();
        let guard = syncing.clone();
        btn.connect_toggled(move |b| {
            if guard.get() || !b.is_active() {
                return;
            }
            let active = {
                let mut s = st.borrow_mut();
                let _ = s.tool.select_pen_slot(idx);
                s.tool.active()
            };
            sync(active);
            c.queue_draw();
        });
    }

    {
        let st = state.clone();
        let c = canvas.clone();
        let sync = sync_ui.clone();
        let guard = syncing.clone();
        eraser_btn.connect_toggled(move |b| {
            if guard.get() {
                return;
            }
            let active = {
                let mut s = st.borrow_mut();
                if b.is_active() {
                    s.tool.select_last_eraser();
                } else {
                    s.tool.select_last_pen();
                }
                s.tool.active()
            };
            sync(active);
            c.queue_draw();
        });
    }

    {
        let sync = sync_ui.clone();
        state.borrow_mut().set_on_tool_changed(move |active| {
            sync(active);
        });
    }

    // === Right: Paper/Input Settings + Zoom Controls ===
    let paper_btn = MenuButton::new();
    paper_btn.set_icon_name("preferences-other-symbolic");
    paper_btn.set_tooltip_text(Some("Paper Template, Background Color & Input Mode"));
    paper_btn.set_popover(Some(&build_paper_and_input_popover(state.clone(), canvas)));

    let zoom_out = Button::from_icon_name("zoom-out-symbolic");
    zoom_out.set_tooltip_text(Some("Zoom Out (Ctrl+-)"));
    {
        let st = state.clone();
        let c = canvas.clone();
        zoom_out.connect_clicked(move |_| {
            let anchor = ScreenPoint::new(f64::from(c.width()) * 0.5, f64::from(c.height()) * 0.5);
            st.borrow_mut().viewport.zoom_at(anchor, 1.0 / 1.25);
            c.queue_draw();
        });
    }

    let zoom_reset = Button::with_label("100%");
    zoom_reset.set_tooltip_text(Some("Reset Zoom (Ctrl+0)"));
    {
        let st = state.clone();
        let c = canvas.clone();
        zoom_reset.connect_clicked(move |_| {
            let anchor = ScreenPoint::new(f64::from(c.width()) * 0.5, f64::from(c.height()) * 0.5);
            st.borrow_mut().viewport.set_zoom_at(anchor, 1.0);
            c.queue_draw();
        });
    }

    let zoom_in = Button::from_icon_name("zoom-in-symbolic");
    zoom_in.set_tooltip_text(Some("Zoom In (Ctrl++)"));
    {
        let st = state.clone();
        let c = canvas.clone();
        zoom_in.connect_clicked(move |_| {
            let anchor = ScreenPoint::new(f64::from(c.width()) * 0.5, f64::from(c.height()) * 0.5);
            st.borrow_mut().viewport.zoom_at(anchor, 1.25);
            c.queue_draw();
        });
    }

    header.pack_end(&paper_btn);
    header.pack_end(&zoom_in);
    header.pack_end(&zoom_reset);
    header.pack_end(&zoom_out);

    header
}

fn build_brush_popover(state: SharedState, canvas: &InkCanvas) -> Popover {
    let pop = Popover::new();
    let root = GtkBox::new(Orientation::Vertical, 8);
    root.set_margin_top(10);
    root.set_margin_bottom(10);
    root.set_margin_start(10);
    root.set_margin_end(10);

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
            let mut s = st.borrow_mut();
            let slot = s.tool.last_pen_slot();
            let mut style = s.tool.current_pen_style();
            style.kind = kind;
            if kind.is_highlighter() && style.width < 12.0 {
                style.width = 20.0;
            }
            let _ = s.tool.update_pen_slot(slot, style);
            let _ = s.tool.select_pen_slot(slot);
            s.notify_tool_changed();
            drop(s);
            c.queue_draw();
        });
        kinds_box.append(&btn);
    }
    root.append(&kinds_box);

    let width_label = Label::new(Some("Stroke Width"));
    width_label.set_halign(Align::Start);
    root.append(&width_label);

    let width_scale = Scale::with_range(Orientation::Horizontal, 1.0, 40.0, 0.5);
    width_scale.set_value(3.0);
    width_scale.set_draw_value(true);
    {
        let st = state.clone();
        width_scale.connect_value_changed(move |sc| {
            let mut s = st.borrow_mut();
            let slot = s.tool.last_pen_slot();
            let mut style = s.tool.current_pen_style();
            style.width = sc.value() as f32;
            let _ = s.tool.update_pen_slot(slot, style);
        });
    }
    root.append(&width_scale);

    let color_label = Label::new(Some("Color"));
    color_label.set_halign(Align::Start);
    root.append(&color_label);

    let grid = gtk4::Grid::new();
    grid.set_row_spacing(4);
    grid.set_column_spacing(4);
    for (i, &(name, color)) in PALETTE.iter().enumerate() {
        let btn = Button::with_label(name);
        let st = state.clone();
        btn.connect_clicked(move |_| {
            let mut s = st.borrow_mut();
            let slot = s.tool.last_pen_slot();
            let mut style = s.tool.current_pen_style();
            style.color = color;
            let _ = s.tool.update_pen_slot(slot, style);
        });
        grid.attach(&btn, (i % 4) as i32, (i / 4) as i32, 1, 1);
    }
    root.append(&grid);

    pop.set_child(Some(&root));
    pop
}

fn build_eraser_popover(state: SharedState, canvas: &InkCanvas) -> Popover {
    let pop = Popover::new();
    let root = GtkBox::new(Orientation::Vertical, 6);
    root.set_margin_top(10);
    root.set_margin_bottom(10);
    root.set_margin_start(10);
    root.set_margin_end(10);

    let modes: &[(&str, EraserMode)] = &[
        ("Stroke Eraser", EraserMode::Stroke),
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
                s.notify_tool_changed();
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

    let stab_lbl = Label::new(Some("Stroke Stabilizer (Xournal++ Style)"));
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
        if preset == StabilizerPreset::Medium {
            radio.set_active(true);
        }
        let st = state.clone();
        radio.connect_toggled(move |r| {
            if r.is_active() {
                st.borrow_mut().smoother.set_preset(preset);
            }
        });
        stab_box.append(&radio);
    }
    root.append(&stab_box);

    pop.set_child(Some(&root));
    pop
}
