use std::cell::RefCell;
use std::rc::Rc;

use gtk4::prelude::*;
use gtk4::{gdk, gio, glib, EventControllerKey, FileDialog, FileFilter};
use libadwaita as adw;
use swiftnote_core::{InkMode, ScreenPoint};
use swiftnote_render::{load_document_png, save_document_png};

use crate::canvas::InkCanvas;
use crate::state::{EditorState, SharedState};
use crate::toolbar::build_chrome;

pub fn build_main_window(app: &adw::Application) -> anyhow::Result<adw::ApplicationWindow> {
    let state = Rc::new(RefCell::new(EditorState::new()?));
    let canvas = InkCanvas::new(state.clone());
    let chrome = build_chrome(state.clone(), &canvas);

    let toolbar_view = adw::ToolbarView::new();
    toolbar_view.add_top_bar(&chrome.header);
    toolbar_view.set_content(Some(&canvas));
    toolbar_view.add_bottom_bar(&chrome.status_bar);

    let window = adw::ApplicationWindow::builder()
        .application(app)
        .title("Swift Note")
        .default_width(1240)
        .default_height(840)
        .content(&toolbar_view)
        .build();

    // Wire Open & Save native FileDialog buttons
    {
        let st = state.clone();
        let c = canvas.clone();
        let win_weak = window.downgrade();
        chrome.open_btn.connect_clicked(move |_| {
            if let Some(win) = win_weak.upgrade() {
                trigger_open_dialog(&win, st.clone(), c.clone());
            }
        });
    }
    {
        let st = state.clone();
        let win_weak = window.downgrade();
        chrome.save_btn.connect_clicked(move |_| {
            if let Some(win) = win_weak.upgrade() {
                trigger_save_dialog(&win, st.clone(), false);
            }
        });
    }
    {
        let win_weak = window.downgrade();
        chrome.fullscreen_btn.connect_clicked(move |_| {
            if let Some(w) = win_weak.upgrade() {
                if w.is_fullscreen() {
                    w.unfullscreen();
                } else {
                    w.fullscreen();
                }
            }
        });
    }

    // Global keyboard shortcuts (Scrble Ink + Xournal++ ergonomics):
    // Ctrl+Z/Y (Undo/Redo), Ctrl+S/O (Save/Open), I (Ink), E (Eraser), V (Laser), G (Ink-to-Shape),
    // Space hold (Pan), Shift hold (Snap straight line), Ctrl+0/+/- (Zoom), F11 (Fullscreen).
    let key_ctrl = EventControllerKey::new();
    {
        let st = state.clone();
        let c = canvas.clone();
        let win_weak = window.downgrade();
        key_ctrl.connect_key_pressed(move |_, key, _, mods| {
            let ctrl = mods.contains(gdk::ModifierType::CONTROL_MASK);
            let mut handled = true;

            if ctrl {
                match key {
                    gdk::Key::z | gdk::Key::Z => {
                        if st.borrow_mut().undo() {
                            c.queue_draw();
                        }
                    }
                    gdk::Key::y | gdk::Key::Y => {
                        if st.borrow_mut().redo() {
                            c.queue_draw();
                        }
                    }
                    gdk::Key::s | gdk::Key::S => {
                        if let Some(win) = win_weak.upgrade() {
                            let force_as = mods.contains(gdk::ModifierType::SHIFT_MASK);
                            trigger_save_dialog(&win, st.clone(), force_as);
                        }
                    }
                    gdk::Key::o | gdk::Key::O => {
                        if let Some(win) = win_weak.upgrade() {
                            trigger_open_dialog(&win, st.clone(), c.clone());
                        }
                    }
                    gdk::Key::_0 => {
                        let anchor = ScreenPoint::new(
                            f64::from(c.width()) * 0.5,
                            f64::from(c.height()) * 0.5,
                        );
                        {
                            let mut s = st.borrow_mut();
                            s.viewport.set_zoom_at(anchor, 1.0);
                            s.notify_ui_changed();
                        }
                        c.queue_draw();
                    }
                    gdk::Key::plus | gdk::Key::equal => {
                        let anchor = ScreenPoint::new(
                            f64::from(c.width()) * 0.5,
                            f64::from(c.height()) * 0.5,
                        );
                        {
                            let mut s = st.borrow_mut();
                            s.viewport.zoom_at(anchor, 1.25);
                            s.notify_ui_changed();
                        }
                        c.queue_draw();
                    }
                    gdk::Key::minus => {
                        let anchor = ScreenPoint::new(
                            f64::from(c.width()) * 0.5,
                            f64::from(c.height()) * 0.5,
                        );
                        {
                            let mut s = st.borrow_mut();
                            s.viewport.zoom_at(anchor, 1.0 / 1.25);
                            s.notify_ui_changed();
                        }
                        c.queue_draw();
                    }
                    _ => handled = false,
                }
            } else {
                match key {
                    gdk::Key::i | gdk::Key::I => {
                        {
                            let mut s = st.borrow_mut();
                            s.tool.select_last_pen();
                            s.notify_ui_changed();
                        }
                        c.queue_draw();
                    }
                    gdk::Key::e | gdk::Key::E => {
                        {
                            let mut s = st.borrow_mut();
                            s.tool.select_last_eraser();
                            s.notify_ui_changed();
                        }
                        c.queue_draw();
                    }
                    gdk::Key::v | gdk::Key::V => {
                        {
                            let mut s = st.borrow_mut();
                            s.tool.select_laser_pointer();
                            s.notify_ui_changed();
                        }
                        c.queue_draw();
                    }
                    gdk::Key::g | gdk::Key::G => {
                        {
                            let mut s = st.borrow_mut();
                            s.tool.ink_mode = match s.tool.ink_mode {
                                InkMode::Freehand => InkMode::InkToShapeAndLine,
                                InkMode::InkToShapeAndLine => InkMode::Freehand,
                            };
                            s.notify_ui_changed();
                        }
                        c.queue_draw();
                    }
                    gdk::Key::space => {
                        st.borrow_mut().space_pan_held = true;
                        c.set_cursor_from_name(Some("grab"));
                    }
                    gdk::Key::Shift_L | gdk::Key::Shift_R => {
                        st.borrow_mut().shift_line_held = true;
                        handled = false;
                    }
                    gdk::Key::F11 => {
                        if let Some(w) = win_weak.upgrade() {
                            if w.is_fullscreen() {
                                w.unfullscreen();
                            } else {
                                w.fullscreen();
                            }
                        }
                    }
                    _ => handled = false,
                }
            }

            if handled {
                glib::Propagation::Stop
            } else {
                glib::Propagation::Proceed
            }
        });
    }
    {
        let st = state;
        let c = canvas;
        key_ctrl.connect_key_released(move |_, key, _, _| match key {
            gdk::Key::space => {
                st.borrow_mut().space_pan_held = false;
                c.set_cursor_from_name(Some("crosshair"));
            }
            gdk::Key::Shift_L | gdk::Key::Shift_R => {
                st.borrow_mut().shift_line_held = false;
            }
            _ => {}
        });
    }
    window.add_controller(key_ctrl);

    Ok(window)
}

fn png_file_filters() -> gio::ListStore {
    let filter = FileFilter::new();
    filter.set_name(Some("Swift Note Editable PNG (*.png)"));
    filter.add_suffix("png");
    let store = gio::ListStore::new::<FileFilter>();
    store.append(&filter);
    store
}

fn trigger_save_dialog(window: &adw::ApplicationWindow, state: SharedState, force_save_as: bool) {
    if !force_save_as {
        if let Some(existing_path) = state.borrow().current_file.clone() {
            let doc_clone = state.borrow().doc.clone();
            match save_document_png(&doc_clone, &existing_path, 2.0) {
                Ok(()) => {
                    let mut s = state.borrow_mut();
                    s.has_unsaved_changes = false;
                    s.notify_ui_changed();
                    tracing::info!(path = %existing_path.display(), "saved Swift Note PNG");
                }
                Err(err) => {
                    tracing::error!(error = %err, "failed to save Swift Note PNG");
                }
            }
            return;
        }
    }

    let suggested_name = format!("{}.png", state.borrow().doc.title);
    let dialog = FileDialog::builder()
        .title("Save Swift Note (Editable PNG)")
        .initial_name(&suggested_name)
        .filters(&png_file_filters())
        .build();

    let win = window.clone();
    glib::MainContext::default().spawn_local(async move {
        if let Ok(file) = dialog.save_future(Some(&win)).await {
            if let Some(mut path) = file.path() {
                if path.extension().is_none() {
                    path.set_extension("png");
                }
                let doc_clone = {
                    let mut s = state.borrow_mut();
                    if let Some(stem) = path.file_stem().and_then(|n| n.to_str()) {
                        s.doc.title = stem.to_string();
                    }
                    s.doc.clone()
                };
                match save_document_png(&doc_clone, &path, 2.0) {
                    Ok(()) => {
                        let mut s = state.borrow_mut();
                        s.current_file = Some(path.clone());
                        s.has_unsaved_changes = false;
                        s.notify_ui_changed();
                        tracing::info!(path = %path.display(), "saved Swift Note PNG");
                    }
                    Err(err) => {
                        tracing::error!(error = %err, "failed to save Swift Note PNG");
                    }
                }
            }
        }
    });
}

fn trigger_open_dialog(window: &adw::ApplicationWindow, state: SharedState, canvas: InkCanvas) {
    let dialog = FileDialog::builder()
        .title("Open Swift Note PNG")
        .filters(&png_file_filters())
        .build();

    let win = window.clone();
    glib::MainContext::default().spawn_local(async move {
        if let Ok(file) = dialog.open_future(Some(&win)).await {
            if let Some(path) = file.path() {
                match load_document_png(&path) {
                    Ok(doc) => {
                        state.borrow_mut().replace_document(doc, Some(path.clone()));
                        canvas.queue_draw();
                        tracing::info!(path = %path.display(), "opened Swift Note PNG");
                    }
                    Err(err) => {
                        tracing::error!(error = %err, path = %path.display(), "failed to open Swift Note PNG");
                    }
                }
            }
        }
    });
}
