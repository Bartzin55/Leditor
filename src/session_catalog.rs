//! Named snapshots keep their own display name and last-opened time. A copied
//! file is sufficient to restore a preset; the only separate key is startup.
use crate::session;
use gtk::glib;
use std::{
    fs, io,
    path::{Path, PathBuf},
};

#[derive(Clone, Debug)]
pub struct Entry {
    pub id: String,
    pub name: String,
    pub opened: i64, // microseconds since the Unix epoch
}

pub fn path(dir: &Path, id: Option<&str>) -> io::Result<PathBuf> {
    match id {
        None => Ok(dir.join("session.ini")),
        Some(id) if glib::uuid_string_is_valid(id) => Ok(dir.join(format!("session-{id}.ini"))),
        _ => Err(io::Error::new(
            io::ErrorKind::InvalidInput,
            "Invalid session ID",
        )),
    }
}

impl Entry {
    pub fn new(name: String) -> Self {
        Self {
            id: glib::uuid_string_random().into(),
            name,
            opened: 0,
        }
    }

    pub fn read(dir: &Path, id: &str) -> io::Result<Self> {
        let key = session::read(&path(dir, Some(id))?).map_err(io::Error::other)?;
        Self::metadata(id, &key)
    }

    pub fn metadata(id: &str, key: &glib::KeyFile) -> io::Result<Self> {
        Ok(Self {
            id: id.to_owned(),
            name: key
                .string("preset", "name")
                .map_err(io::Error::other)?
                .into(),
            opened: key.int64("preset", "opened").unwrap_or(0),
        })
    }

    pub fn write(&self, dir: &Path, key: &glib::KeyFile) -> io::Result<()> {
        key.set_string("preset", "name", &self.name);
        key.set_int64("preset", "opened", self.opened);
        session::write(&path(dir, Some(&self.id))?, key)
    }
}

pub fn list(dir: &Path) -> io::Result<Vec<Entry>> {
    let files = match fs::read_dir(dir) {
        Err(e) if e.kind() == io::ErrorKind::NotFound => return Ok(vec![]),
        other => other?,
    };
    let mut entries = Vec::new();
    for file in files {
        let file = file?;
        let name = file.file_name();
        let Some(id) = name
            .to_str()
            .and_then(|s| s.strip_prefix("session-"))
            .and_then(|s| s.strip_suffix(".ini"))
            .filter(|s| glib::uuid_string_is_valid(s))
        else {
            continue;
        };
        // Keep an unreadable backup visible for deletion without hiding valid peers.
        entries.push(Entry::read(dir, id).unwrap_or_else(|_| Entry {
            id: id.to_owned(),
            name: name.to_string_lossy().into_owned(),
            opened: 0,
        }));
    }
    entries.sort_by(|a, b| b.opened.cmp(&a.opened).then_with(|| a.name.cmp(&b.name)));
    Ok(entries)
}

pub fn same_name(a: &str, b: &str) -> bool {
    a.to_lowercase() == b.to_lowercase()
}

pub fn available_name(entries: &[Entry], mut name: impl FnMut(u32) -> String) -> String {
    (1..)
        .map(&mut name)
        .find(|s| !entries.iter().any(|e| same_name(&e.name, s)))
        .unwrap()
}

pub fn remember(dir: &Path, id: Option<&str>) -> io::Result<()> {
    let key = glib::KeyFile::new();
    key.set_string("startup", "session", id.unwrap_or("global"));
    session::write(&dir.join("startup.ini"), &key)
}

pub fn last(dir: &Path) -> io::Result<Option<String>> {
    let pointer = dir.join("startup.ini");
    if !pointer.try_exists()? {
        return Ok(None);
    }
    let key = session::read(&pointer).map_err(io::Error::other)?;
    let id = key.string("startup", "session").map_err(io::Error::other)?;
    if id == "global" || !path(dir, Some(&id))?.try_exists()? {
        Ok(None)
    } else {
        Ok(Some(id.into()))
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn copied_preset_and_removed_startup_fallback() {
        let source = tempfile::tempdir().unwrap();
        let backup = tempfile::tempdir().unwrap();
        let mut entry = Entry::new("Área / cliente A".into());
        entry.opened = 12345;
        let key = glib::KeyFile::new();
        key.set_string("tab-0", "text", "alteração pendente");
        entry.write(source.path(), &key).unwrap();
        let filename = path(source.path(), Some(&entry.id)).unwrap();
        let restored = path(backup.path(), Some(&entry.id)).unwrap();
        fs::copy(filename, &restored).unwrap();
        let items = list(backup.path()).unwrap();
        assert_eq!(items[0].name, entry.name);
        assert_eq!(items[0].opened, entry.opened);
        assert_eq!(
            session::read(&restored)
                .unwrap()
                .string("tab-0", "text")
                .unwrap(),
            "alteração pendente"
        );
        assert!(path(backup.path(), Some("../settings")).is_err());
        remember(backup.path(), Some(&entry.id)).unwrap();
        assert_eq!(last(backup.path()).unwrap().as_ref(), Some(&entry.id));
        fs::remove_file(restored).unwrap();
        assert!(last(backup.path()).unwrap().is_none());
    }
}
