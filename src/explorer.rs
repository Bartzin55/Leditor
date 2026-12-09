// SPDX-License-Identifier: GPL-3.0-or-later
//! Qt selects paths and exposes the OS clipboard/trash. The explorer's
//! commands share the same filesystem implementation as tab rename and drag.
use crate::engine::{files, Bytes};
use std::{ffi::c_void, fs, path::Path};
type Panel = *mut c_void;
#[derive(Clone, Copy, PartialEq)]
#[repr(i32)]
#[allow(dead_code)]
enum Command {
    NewFile,
    NewFolder,
    Rename,
    Cut,
    Copy,
    Paste,
    Duplicate,
    Delete,
    Absolute,
    Relative,
}
extern "C" {
    fn folder_prompt(panel: Panel, command: Command, initial: Bytes) -> Bytes;
    fn folder_error(panel: Panel, message: Bytes);
    fn folder_open(panel: Panel, path: Bytes, directory: bool);
    fn folder_changed(panel: Panel, from: Bytes, to: Bytes);
    fn folder_clip_file(panel: Panel, path: Bytes, cut: bool);
    fn folder_clip_text(path: Bytes);
    fn folder_clip_read(panel: Panel, moving: *mut bool) -> Bytes;
    fn folder_clip_clear(panel: Panel);
    fn folder_trash(panel: Panel, path: Bytes) -> bool;
}
const INVALID: &str = "Invalid source or file name.";
fn string(p: &Path) -> String {
    // Qt accepts slash separators on both platforms. Keep Linux backslashes.
    let text = p.to_string_lossy().into_owned();
    #[cfg(windows)]
    let text = text.replace('\\', "/");
    text
}
fn parent_for(p: &Path) -> &Path {
    if p.is_dir() {
        p
    } else {
        p.parent().unwrap_or(p)
    }
}
unsafe fn name(panel: Panel, cmd: Command, initial: &str) -> Result<Option<String>, String> {
    let value = folder_prompt(panel, cmd, initial.as_bytes().into());
    if value.data.is_null() {
        return Ok(None);
    }
    let name = value.text().to_owned();
    if name == initial && cmd == Command::Rename {
        return Ok(None);
    }
    if !files::valid(&name) {
        return Err(INVALID.into());
    }
    Ok(Some(name))
}
unsafe fn create(panel: Panel, dir: &Path, cmd: Command, open_root: bool) -> Result<(), String> {
    let Some(name) = name(panel, cmd, "")? else {
        return Ok(());
    };
    let path = dir.join(name);
    let directory = cmd == Command::NewFolder;
    if directory {
        fs::create_dir(&path).map_err(|_| {
            "Could not create the folder. Check its name and permissions.".to_owned()
        })?;
    } else {
        fs::OpenOptions::new()
            .write(true)
            .create_new(true)
            .open(&path)
            .map_err(|e| e.to_string())?;
    }
    if !directory || open_root {
        folder_open(panel, string(&path).as_bytes().into(), directory);
    }
    Ok(())
}
unsafe fn moved(panel: Panel, from: &Path, to: &Path) {
    folder_changed(
        panel,
        string(from).as_bytes().into(),
        string(to).as_bytes().into(),
    );
}
unsafe fn run(
    panel: Panel,
    cmd: Command,
    path: &Path,
    root: &Path,
    open_root: bool,
) -> Result<(), String> {
    match cmd {
        Command::Absolute | Command::Relative => {
            let value = if cmd == Command::Absolute {
                let value = string(path);
                #[cfg(windows)]
                let value = value.replace('/', "\\");
                value
            } else {
                let rel = path.strip_prefix(root).map_err(|_| INVALID)?;
                format!(
                    "{}//{}",
                    root.file_name().unwrap_or_default().to_string_lossy(),
                    string(rel)
                )
            };
            folder_clip_text(value.as_bytes().into());
            return Ok(());
        }
        Command::NewFile | Command::NewFolder => {
            return create(panel, parent_for(path), cmd, open_root)
        }
        _ => {}
    }
    if !files::occupied(path) {
        return Err("This item no longer exists.".into());
    }
    match cmd {
        Command::Copy | Command::Cut => {
            folder_clip_file(panel, string(path).as_bytes().into(), cmd == Command::Cut)
        }
        Command::Paste => {
            let mut moving = false;
            let data = folder_clip_read(panel, &mut moving);
            if data.data.is_null() {
                return Ok(());
            }
            let source = data.text().to_owned();
            let from = Path::new(&source);
            let dest = parent_for(path).join(from.file_name().ok_or(INVALID)?);
            files::transfer(from, &dest, moving)?;
            if moving {
                folder_clip_clear(panel);
                moved(panel, from, &dest);
            }
        }
        Command::Duplicate => {
            let dest = files::duplicate(path).ok_or(INVALID)?;
            files::transfer(path, &dest, false)?;
        }
        Command::Rename => {
            let initial = path.file_name().and_then(|s| s.to_str()).ok_or(INVALID)?;
            if let Some(name) = name(panel, cmd, initial)? {
                let dest = path.with_file_name(name);
                files::transfer(path, &dest, true)?;
                moved(panel, path, &dest);
            }
        }
        Command::Delete => {
            if path.parent().is_none() {
                return Err(INVALID.into());
            }
            let bytes = string(path);
            if folder_trash(panel, bytes.as_bytes().into()) {
                folder_changed(panel, bytes.as_bytes().into(), b"".as_slice().into());
            }
        }
        _ => {}
    }
    Ok(())
}
#[no_mangle]
unsafe extern "C" fn ed_explorer(
    panel: Panel,
    cmd: Command,
    path: Bytes,
    root: Bytes,
    open_root: bool,
) {
    if let Err(message) = run(
        panel,
        cmd,
        Path::new(path.text()),
        Path::new(root.text()),
        open_root,
    ) {
        folder_error(panel, message.as_bytes().into());
    }
}
