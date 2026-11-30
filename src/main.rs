#![cfg_attr(target_os = "windows", windows_subsystem = "windows")]
mod activation;
mod app_icon;
mod editor_view;
mod file_icon;
mod input_method;
#[cfg(target_os = "linux")]
mod linux_install;
mod markdown;
mod markdown_image;
mod markdown_network;
mod markdown_paths;
mod minimap;
mod popups;
mod session;
mod session_catalog;
mod shortcuts;
mod tab;
mod terminal;
#[cfg(test)]
mod test_support;
mod ui;
mod viewer;
use gtk::prelude::*;
fn main() -> gtk::glib::ExitCode {
    configure_platform();
    #[cfg(target_os = "linux")]
    if let Err(error) = linux_install::integrate() {
        eprintln!("Leditor: desktop integration failed: {error}");
    }
    gtk::glib::set_application_name("Leditor");
    let app = gtk::Application::builder()
        .application_id("io.github.leditor.Leditor")
        .build();
    app.connect_activate(ui::build);
    if let Err(e) = app.register(gtk::gio::Cancellable::NONE) {
        eprintln!("Leditor: {e}");
        return gtk::glib::ExitCode::FAILURE;
    }
    let _primary = if app.dbus_connection().is_none() {
        match activation::register(
            &app,
            &gtk::glib::user_cache_dir().join("leditor/activation"),
        ) {
            Ok(Some(primary)) => Some(primary),
            Ok(None) => return gtk::glib::ExitCode::SUCCESS,
            Err(e) => {
                eprintln!("Leditor: {e}");
                return gtk::glib::ExitCode::FAILURE;
            }
        }
    } else {
        None
    };
    app.run()
}

fn configure_platform() {
    // Set before GTK initialization. User-tested Windows compatibility profile;
    // reduces resize artifacts but does not fully fix live resize (RESIZE.md).
    // Explicit environment overrides remain available for diagnosis.
    #[cfg(target_os = "windows")]
    for (name, value) in [
        ("GTK_CSD", "0"),
        ("GSK_RENDERER", "cairo"),
        ("GDK_DEBUG", "dcomp"),
    ] {
        if std::env::var_os(name).is_none() {
            std::env::set_var(name, value);
        }
    }
}

mod text_ops;
