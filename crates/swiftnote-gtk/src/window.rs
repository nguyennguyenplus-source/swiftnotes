use std::cell::RefCell;
use std::path::PathBuf;
use std::rc::Rc;

use gtk4::prelude::*;
use gtk4::{gdk, gio, glib, AlertDialog, EventControllerKey, FileDialog, FileFilter};
use libadwaita as adw;
use libadwaita::prelude::AdwApplicationWindowExt;
use swiftnote_core::{InkMode, ScreenPoint};
use swiftnote_render::{load_document_png, save_document_png};

use crate::canvas::InkCanvas;
use crate::state::{EditorState, SharedState};
use crate::toolbar::build_chrome;

pub fn build_main_window(app: &adw::Application) -> anyhow::Result<adw::ApplicationWindow> {
    let state = Rc::new(RefCell::new(EditorState::new()?));
    let canvas = InkCanvas::new(state.clone());

    let window = adw::ApplicationWindow::builder()
        .application(app)
        .title("Untitled — Swift Note")
        .default_width(1240)
        .default_height(840)
        .build();

    let chrome = build_chrome(state.clone(), &canvas, &window);

    let toolbar_view = adw::ToolbarView::new();
    toolbar_view.add_top_bar(&chrome.header);
    toolbar_view.set_content(Some(&canvas));
    toolbar_view.add_bottom_bar(&chrome.status_bar);
    window.set_content(Some(&toolbar_view));

    // Reset transient modifier keys (Space pan / Shift line) and finish any active gesture
    // whenever the window loses focus (e.g. Alt-Tab, screenshot tool, or FileDialog).
    {
        let st = state.clone();
        let c = canvas.clone();
        window.connect_is_active_notify(move |win| {
            if !win.is_active() {
                let changed = st.borrow_mut().on_window_focus_lost();
                c.set_cursor_from_name(Some("crosshair"));
                if changed {
                    c.queue_draw();
                }
            }
        });
    }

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
                    gdk::Key::n | gdk::Key::N => {
                        st.borrow_mut().new_document();
                        c.queue_draw();
                    }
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
                        if st.borrow_mut().set_shift_held(true) {
                            c.queue_draw();
                        }
                        handled = false;
                    }
                    gdk::Key::Page_Up => {
                        st.borrow_mut().scroll_page_step(1.0);
                        c.queue_draw();
                    }
                    gdk::Key::Page_Down => {
                        st.borrow_mut().scroll_page_step(-1.0);
                        c.queue_draw();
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
                if st.borrow_mut().set_shift_held(false) {
                    c.queue_draw();
                }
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

fn show_error_dialog(window: &adw::ApplicationWindow, title: &str, detail: &str) {
    let alert = AlertDialog::builder()
        .modal(true)
        .message(title)
        .detail(detail)
        .build();
    alert.show(Some(window));
}

fn save_to_path_async(
    window: adw::ApplicationWindow,
    state: SharedState,
    path: PathBuf,
    update_title: bool,
) {
    let new_title = if update_title {
        path.file_stem()
            .and_then(|n| n.to_str())
            .map(ToString::to_string)
    } else {
        None
    };
    let mut doc_clone = state.borrow().doc.clone();
    if let Some(ref title) = new_title {
        doc_clone.title.clone_from(title);
    }

    glib::MainContext::default().spawn_local(async move {
        let save_path = path.clone();
        let outcome =
            gio::spawn_blocking(move || save_document_png(&doc_clone, &save_path, 2.0)).await;
        match outcome {
            Ok(Ok(())) => {
                let mut s = state.borrow_mut();
                if let Some(title) = new_title {
                    s.doc.title = title;
                }
                s.current_file = Some(path.clone());
                s.has_unsaved_changes = false;
                s.notify_ui_changed();
                tracing::info!(path = %path.display(), "saved Swift Note PNG");
            }
            Ok(Err(err)) => {
                tracing::error!(error = %err, "failed to save Swift Note PNG");
                show_error_dialog(&window, "Could Not Save Note", &err.to_string());
            }
            Err(_) => {
                tracing::error!("background save task panicked");
                show_error_dialog(
                    &window,
                    "Could Not Save Note",
                    "An unexpected internal error occurred while writing the file.",
                );
            }
        }
    });
}

fn trigger_save_dialog(window: &adw::ApplicationWindow, state: SharedState, force_save_as: bool) {
    if !force_save_as {
        let existing_path = state.borrow().current_file.clone();
        if let Some(existing_path) = existing_path {
            save_to_path_async(window.clone(), state, existing_path, false);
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
                save_to_path_async(win, state, path, true);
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
                let load_path = path.clone();
                let outcome = gio::spawn_blocking(move || load_document_png(&load_path)).await;
                match outcome {
                    Ok(Ok(doc)) => {
                        state.borrow_mut().replace_document(doc, Some(path.clone()));
                        canvas.queue_draw();
                        tracing::info!(path = %path.display(), "opened Swift Note PNG");
                    }
                    Ok(Err(err)) => {
                        tracing::error!(error = %err, path = %path.display(), "failed to open Swift Note PNG");
                        show_error_dialog(
                            &win,
                            "Could Not Open Note",
                            &format!(
                                "Make sure this PNG was saved by Swift Note.\n\nDetails: {err}"
                            ),
                        );
                    }
                    Err(_) => {
                        tracing::error!("background open task panicked");
                        show_error_dialog(
                            &win,
                            "Could Not Open Note",
                            "An unexpected internal error occurred while reading the file.",
                        );
                    }
                }
            }
        }
    });
}
