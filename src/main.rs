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
    #[cfg(windows)]
    let _loader_cache = configure_msi_runtime();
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

#[cfg(windows)]
fn configure_msi_runtime() -> Option<tempfile::NamedTempFile> {
    use std::io::Write;
    use std::os::windows::process::CommandExt;
    let exe = std::env::current_exe().ok()?;
    let bin = exe.parent()?;
    let root = bin.parent()?;
    if !root.join("share/leditor/msi-runtime").is_file() {
        return None;
    }
    for (key, path) in [
        ("XDG_DATA_DIRS", "share"),
        ("GSETTINGS_SCHEMA_DIR", "share/glib-2.0/schemas"),
        ("GIO_EXTRA_MODULES", "lib/gio/modules"),
        ("SSL_CERT_FILE", "etc/ssl/certs/ca-bundle.crt"),
    ] {
        std::env::set_var(key, root.join(path));
    }
    let modules = root.join("lib/gdk-pixbuf-2.0/2.10.0/loaders");
    let plugins: Vec<_> = std::fs::read_dir(modules)
        .ok()?
        .flatten()
        .map(|entry| entry.path())
        .filter(|p| p.extension().is_some_and(|e| e == "dll"))
        .collect();
    if plugins.is_empty() {
        return None;
    }
    let result = std::process::Command::new(bin.join("gdk-pixbuf-query-loaders.exe"))
        .current_dir(bin)
        .args(plugins)
        .creation_flags(0x08000000)
        .output()
        .ok()?;
    if !result.status.success() {
        return None;
    }
    let mut cache = tempfile::NamedTempFile::new().ok()?;
    cache.write_all(&result.stdout).ok()?;
    std::env::set_var("GDK_PIXBUF_MODULE_FILE", cache.path());
    Some(cache)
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
