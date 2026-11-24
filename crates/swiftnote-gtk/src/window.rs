use std::cell::RefCell;
use std::rc::Rc;

use gtk4::prelude::*;
use gtk4::{gdk, glib, EventControllerKey};
use libadwaita as adw;
use swiftnote_core::ScreenPoint;

use crate::canvas::InkCanvas;
use crate::state::EditorState;
use crate::toolbar::build_header_bar;

pub fn build_main_window(app: &adw::Application) -> anyhow::Result<adw::ApplicationWindow> {
    let state = Rc::new(RefCell::new(EditorState::new()?));
    let canvas = InkCanvas::new(state.clone());
    let header = build_header_bar(state.clone(), &canvas);

    let toolbar_view = adw::ToolbarView::new();
    toolbar_view.add_top_bar(&header);
    toolbar_view.set_content(Some(&canvas));

    let window = adw::ApplicationWindow::builder()
        .application(app)
        .title("Swift Note")
        .default_width(1200)
        .default_height(820)
        .content(&toolbar_view)
        .build();

    // Global keyboard shortcuts matching Scrble Ink (Ctrl+Z, Ctrl+Y, I, E, Ctrl+0/+/-, F11)
    let key_ctrl = EventControllerKey::new();
    {
        let st = state;
        let c = canvas;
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
                    gdk::Key::_0 => {
                        let anchor = ScreenPoint::new(
                            f64::from(c.width()) * 0.5,
                            f64::from(c.height()) * 0.5,
                        );
                        st.borrow_mut().viewport.set_zoom_at(anchor, 1.0);
                        c.queue_draw();
                    }
                    gdk::Key::plus | gdk::Key::equal => {
                        let anchor = ScreenPoint::new(
                            f64::from(c.width()) * 0.5,
                            f64::from(c.height()) * 0.5,
                        );
                        st.borrow_mut().viewport.zoom_at(anchor, 1.25);
                        c.queue_draw();
                    }
                    gdk::Key::minus => {
                        let anchor = ScreenPoint::new(
                            f64::from(c.width()) * 0.5,
                            f64::from(c.height()) * 0.5,
                        );
                        st.borrow_mut().viewport.zoom_at(anchor, 1.0 / 1.25);
                        c.queue_draw();
                    }
                    _ => handled = false,
                }
            } else {
                match key {
                    gdk::Key::i | gdk::Key::I => {
                        let mut s = st.borrow_mut();
                        s.tool.select_last_pen();
                        s.notify_tool_changed();
                        drop(s);
                        c.queue_draw();
                    }
                    gdk::Key::e | gdk::Key::E => {
                        let mut s = st.borrow_mut();
                        s.tool.select_last_eraser();
                        s.notify_tool_changed();
                        drop(s);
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
    window.add_controller(key_ctrl);

    Ok(window)
}
