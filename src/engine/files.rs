// SPDX-License-Identifier: GPL-3.0-or-later
//! Explorer transfers publish a completed copy with an exclusive rename.
//! Keep staging on the destination volume; never remove a source after failure.
use super::Bytes;
use std::{
    fs, io,
    path::{Path, PathBuf},
    sync::atomic::{AtomicU64, Ordering},
};

const INVALID: &str = "Invalid source or file name.";
const EXISTS: &str = "An item with that name already exists.";
const RECURSIVE: &str = "Choose a destination outside the source folder.";
pub(crate) fn valid(name: &str) -> bool {
    if name.trim().is_empty() || name == "." || name == ".." || name.contains(['/', '\0']) {
        return false;
    }
    #[cfg(windows)]
    {
        let stem = name.split('.').next().unwrap_or("").to_ascii_uppercase();
        let numbered = stem
            .strip_prefix("COM")
            .or_else(|| stem.strip_prefix("LPT"));
        if name.ends_with(['.', ' '])
            || name.chars().any(|c| c < ' ' || "<>:\"\\|?*".contains(c))
            || matches!(stem.as_str(), "CON" | "PRN" | "AUX" | "NUL")
            || numbered
                .is_some_and(|n| matches!(n, "1" | "2" | "3" | "4" | "5" | "6" | "7" | "8" | "9"))
        {
            return false;
        }
    }
    true
}
pub(crate) fn occupied(p: &Path) -> bool {
    match fs::symlink_metadata(p) {
        Ok(_) => true,
        Err(e) => e.kind() != io::ErrorKind::NotFound,
    }
}
#[cfg(target_os = "linux")]
fn rename_exclusive(from: &Path, to: &Path) -> io::Result<()> {
    use std::{
        ffi::{c_char, c_int, CString},
        os::unix::ffi::OsStrExt,
    };
    extern "C" {
        fn renameat2(
            oldfd: c_int,
            old: *const c_char,
            newfd: c_int,
            new: *const c_char,
            flags: u32,
        ) -> c_int;
    }
    let a = CString::new(from.as_os_str().as_bytes())?;
    let b = CString::new(to.as_os_str().as_bytes())?;
    // AT_FDCWD, RENAME_NOREPLACE.
    if unsafe { renameat2(-100, a.as_ptr(), -100, b.as_ptr(), 1) } == 0 {
        Ok(())
    } else {
        Err(io::Error::last_os_error())
    }
}
#[cfg(windows)]
fn rename_exclusive(from: &Path, to: &Path) -> io::Result<()> {
    use std::os::windows::ffi::OsStrExt;
    #[link(name = "kernel32")]
    extern "system" {
        fn MoveFileExW(old: *const u16, new: *const u16, flags: u32) -> i32;
    }
    let wide = |path: &Path| {
        path.as_os_str()
            .encode_wide()
            .chain(Some(0))
            .collect::<Vec<_>>()
    };
    let (a, b) = (wide(from), wide(to));
    if unsafe { MoveFileExW(a.as_ptr(), b.as_ptr(), 0) } != 0 {
        Ok(())
    } else {
        Err(io::Error::last_os_error())
    }
}

struct Stage(PathBuf);
impl Stage {
    fn new(parent: &Path) -> io::Result<Self> {
        static NEXT: AtomicU64 = AtomicU64::new(0);
        let builder = fs::DirBuilder::new();
        #[cfg(unix)]
        let builder = {
            use std::os::unix::fs::DirBuilderExt;
            let mut private = builder;
            private.mode(0o700);
            private
        };
        loop {
            let id = NEXT.fetch_add(1, Ordering::Relaxed);
            let path = parent.join(format!(".leditor-copy-{}-{id}", std::process::id()));
            match builder.create(&path) {
                Ok(()) => return Ok(Self(path)),
                Err(e) if e.kind() == io::ErrorKind::AlreadyExists => continue,
                Err(e) => return Err(e),
            }
        }
    }
}
impl Drop for Stage {
    fn drop(&mut self) {
        let _ = fs::remove_dir_all(&self.0);
    }
}
fn copy_entry(from: &Path, to: &Path) -> io::Result<()> {
    let meta = fs::symlink_metadata(from)?;
    if meta.is_symlink() {
        let target = fs::read_link(from)?;
        #[cfg(unix)]
        {
            std::os::unix::fs::symlink(target, to)
        }
        #[cfg(windows)]
        {
            use std::os::windows::fs::{symlink_dir, symlink_file, FileTypeExt};
            if meta.file_type().is_symlink_dir() {
                symlink_dir(target, to)
            } else {
                symlink_file(target, to)
            }
        }
    } else if meta.is_file() {
        fs::copy(from, to).map(|_| ())
    } else if meta.is_dir() {
        fs::create_dir(to)?;
        for entry in fs::read_dir(from)? {
            let item = entry?;
            copy_entry(&item.path(), &to.join(item.file_name()))?;
        }
        fs::set_permissions(to, meta.permissions())
    } else {
        Err(io::Error::new(io::ErrorKind::InvalidInput, INVALID))
    }
}
pub(crate) fn transfer(from: &Path, to: &Path, moving: bool) -> Result<(), String> {
    let os_error = |e: io::Error| e.to_string();
    if from.parent().is_none()
        || !occupied(from)
        || !to.file_name().and_then(|n| n.to_str()).is_some_and(valid)
    {
        return Err(INVALID.into());
    }
    if occupied(to) {
        return Err(EXISTS.into());
    }
    let parent = to
        .parent()
        .ok_or(INVALID)?
        .canonicalize()
        .map_err(os_error)?;
    if from.is_dir() && parent.starts_with(from.canonicalize().map_err(os_error)?) {
        return Err(RECURSIVE.into());
    }
    if moving {
        return rename_exclusive(from, to).map_err(os_error);
    }
    let stage = Stage::new(&parent).map_err(os_error)?;
    let item = stage.0.join("item");
    copy_entry(from, &item).map_err(os_error)?;
    rename_exclusive(&item, to).map_err(os_error)
}
pub(crate) fn duplicate(path: &Path) -> Option<PathBuf> {
    let name = path.file_name()?.to_str()?;
    let suffix = path
        .extension()
        .and_then(|v| v.to_str())
        .filter(|v| !v.is_empty());
    let (stem, ext) = suffix.map_or((name, ""), |s| name.split_at(name.len() - s.len() - 1));
    (2u64..)
        .map(|n| path.with_file_name(format!("{stem}-{n}{ext}")))
        // Let the transfer report permission/I/O failures instead of looping.
        .find(|p| fs::symlink_metadata(p).is_err())
}
#[no_mangle]
unsafe extern "C" fn ed_bytes_free(value: Bytes) {
    if !value.data.is_null() {
        drop(Box::from_raw(std::ptr::slice_from_raw_parts_mut(
            value.data as *mut u8,
            value.len,
        )));
    }
}

#[no_mangle]
unsafe extern "C" fn ed_transfer(from: Bytes, to: Bytes, moving: bool) -> Bytes {
    Bytes::owned(
        transfer(Path::new(from.text()), Path::new(to.text()), moving)
            .err()
            .unwrap_or_default(),
    )
}

#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn prevents_collisions_and_recursive_transfers() {
        let base = Stage::new(&std::env::temp_dir()).unwrap();
        let file = base.0.join("file");
        let other = base.0.join("other");
        fs::write(&file, b"one").unwrap();
        fs::write(&other, b"two").unwrap();
        assert!(transfer(&file, &other, true).is_err());
        assert_eq!(fs::read(&file).unwrap(), b"one");
        assert_eq!(fs::read(&other).unwrap(), b"two");
        assert!(transfer(&base.0, &base.0.join("copy"), false).is_err());
        assert_eq!(duplicate(&file), Some(base.0.join("file-2")));
        assert_eq!(
            duplicate(&base.0.join("content.txt")),
            Some(base.0.join("content-2.txt"))
        );
        assert!(!valid("../escape") && !valid(".."));
    }
}
