//! GApplication normally forwards desktop launches to the primary over the
//! session bus. Without a bus, use a per-user lock and GIO directory monitor.
use gtk::{gio, glib, prelude::*};
use std::{fs, io, path::Path, time::Duration};

pub struct Primary {
    _lock: fs::File,
    _monitor: gio::FileMonitor,
}

pub fn register(app: &gtk::Application, dir: &Path) -> io::Result<Option<Primary>> {
    fs::create_dir_all(dir)?;
    let lock = fs::OpenOptions::new()
        .read(true)
        .write(true)
        .create(true)
        .truncate(false)
        .open(dir.join("primary.lock"))?;
    let mut request = None;
    loop {
        match lock.try_lock() {
            Ok(()) => break,
            Err(fs::TryLockError::Error(e)) => return Err(e),
            Err(fs::TryLockError::WouldBlock) => {}
        }
        if let Some(path) = &request {
            if !fs::exists(path)? {
                return Ok(None);
            }
        } else {
            let path = dir.join(format!("open-{}", glib::uuid_string_random()));
            fs::File::create_new(&path)?;
            request = Some(path);
        }
        std::thread::sleep(Duration::from_millis(75));
    }
    // If the previous primary exited while we were waiting, this process's
    // normal startup activation handles its request.
    if let Some(path) = request {
        let _ = fs::remove_file(path);
    }
    let monitor = gio::File::for_path(dir)
        .monitor_directory(gio::FileMonitorFlags::NONE, gio::Cancellable::NONE)
        .map_err(io::Error::other)?;
    let weak = app.downgrade();
    monitor.connect_changed(move |_, file, _, event| {
        if event == gio::FileMonitorEvent::Created {
            if let (Some(app), Some(path)) = (weak.upgrade(), file.path()) {
                consume(&app, &path);
            }
        }
    });
    // Cover requests issued between lock acquisition and monitor installation.
    let queued: Vec<_> = fs::read_dir(dir)?.collect::<Result<_, _>>()?;
    let weak = app.downgrade();
    glib::idle_add_local_once(move || {
        if let Some(app) = weak.upgrade() {
            for entry in queued {
                consume(&app, &entry.path());
            }
        }
    });
    Ok(Some(Primary {
        _lock: lock,
        _monitor: monitor,
    }))
}

fn consume(app: &gtk::Application, path: &Path) {
    if path
        .file_name()
        .and_then(|s| s.to_str())
        .and_then(|s| s.strip_prefix("open-"))
        .is_some_and(glib::uuid_string_is_valid)
        && fs::remove_file(path).is_ok()
    {
        app.activate();
    }
}
