mod canvas;
mod state;
mod toolbar;
mod window;

use gtk4::prelude::*;
use gtk4::{gdk, CssProvider};
use libadwaita as adw;
use tracing_subscriber::EnvFilter;

const APP_ID: &str = "io.github.nguyennguyenplus_source.swiftnote";
const APP_CSS: &str = include_str!("style.css");

fn install_app_css() {
    let provider = CssProvider::new();
    provider.load_from_string(APP_CSS);
    if let Some(display) = gdk::Display::default() {
        gtk4::style_context_add_provider_for_display(
            &display,
            &provider,
            gtk4::STYLE_PROVIDER_PRIORITY_APPLICATION,
        );
    }
}

fn main() -> gtk4::glib::ExitCode {
    let filter = EnvFilter::try_from_default_env().unwrap_or_else(|_| EnvFilter::new("info"));
    tracing_subscriber::fmt().with_env_filter(filter).init();

    let app = adw::Application::builder().application_id(APP_ID).build();
    app.connect_startup(|_| {
        install_app_css();
    });
    app.connect_activate(|app| match window::build_main_window(app) {
        Ok(win) => win.present(),
        Err(err) => {
            tracing::error!(error = %err, "failed to initialize Swift Note window");
        }
    });

    app.run()
}
