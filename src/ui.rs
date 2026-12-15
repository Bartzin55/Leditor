// SPDX-License-Identifier: GPL-3.0-or-later
//! Synchronous Qt bridge. All calls and callbacks run on the GUI thread.
use super::{document::eol, Editor, OpenError};
use std::{ffi::c_void, slice};

use crate::engine::{files, Bytes};

// Values and signatures correspond to native/bridge.h.
#[repr(i32)]
#[allow(dead_code)]
#[derive(Clone, Copy, PartialEq)]
pub enum Action {
    New,
    Open,
    Close,
    Save,
    SaveAs,
    Quit,
    Duplicate,
    Rename,
    CloseAll,
}
#[repr(i32)]
#[allow(dead_code)]
pub enum Choice {
    Cancel,
    Save,
    Discard,
}
#[repr(i32)]
enum ErrorKind {
    Io,
    InvalidUtf8,
    TooLarge,
    NotRegular,
}

type Dispatch = extern "C" fn(*mut c_void, *mut c_void, Action) -> bool;
extern "C" {
    fn ui_run(
        state: *mut c_void,
        dispatch: Dispatch,
        english: Bytes,
        portuguese: Bytes,
        spanish: Bytes,
        version: Bytes,
    ) -> i32;
    fn ui_count(w: *mut c_void) -> i32;
    fn ui_path(w: *mut c_void) -> Bytes;
    fn ui_binary(w: *mut c_void, path: Bytes, pdf: bool);
    fn ui_needs_prompt(w: *mut c_void) -> bool;
    fn ui_confirm(w: *mut c_void) -> Choice;
    fn ui_choose(w: *mut c_void, save: bool, current: Bytes) -> Bytes;
    fn ui_write(w: *mut c_void, path: Bytes) -> bool;
    fn ui_saved(w: *mut c_void, path: Bytes);
    fn ui_show_document(w: *mut c_void, path: Bytes, text: Bytes, eol: i32, bom: bool);
    fn ui_duplicate(w: *mut c_void);
    fn ui_rename_prompt(w: *mut c_void) -> Bytes;
    fn ui_file_warning(w: *mut c_void, code: i32, detail: Bytes);
    fn ui_rebind(w: *mut c_void, old: Bytes, name: Bytes);
    fn ui_disk_matches(w: *mut c_void) -> bool;
    fn ui_confirm_overwrite(w: *mut c_void) -> bool;
    fn ui_confirm_close_all(w: *mut c_void) -> bool;
    fn ui_close(w: *mut c_void);
    fn ui_active(w: *mut c_void) -> i32;
    fn ui_select(w: *mut c_void, index: i32);
    fn ui_find(w: *mut c_void, path: Bytes) -> i32;
    fn ui_open_error(w: *mut c_void, kind: ErrorKind, detail: Bytes);
}

pub struct View(*mut c_void);

impl View {
    pub fn count(&self) -> usize {
        unsafe { ui_count(self.0) as usize }
    }
    pub fn path(&self) -> Option<String> {
        Self::owned_path(unsafe { ui_path(self.0) })
    }
    pub fn show_binary(&mut self, path: &str, pdf: bool) {
        unsafe { ui_binary(self.0, path.into(), pdf) }
    }
    pub fn needs_prompt(&self) -> bool {
        unsafe { ui_needs_prompt(self.0) }
    }
    pub fn confirm(&mut self) -> Choice {
        unsafe { ui_confirm(self.0) }
    }
    fn choose(&mut self, save: bool, current: &str) -> Option<String> {
        let path = unsafe { ui_choose(self.0, save, current.into()) };
        Self::owned_path(path)
    }
    fn owned_path(path: Bytes) -> Option<String> {
        if path.len == 0 {
            return None;
        }
        // Qt owns the UTF-8 result until the next file dialog. Copy it immediately.
        let bytes = unsafe { slice::from_raw_parts(path.data, path.len) };
        Some(
            std::str::from_utf8(bytes)
                .expect("Qt returned invalid UTF-8")
                .to_owned(),
        )
    }
    pub fn choose_open(&mut self) -> Option<String> {
        self.choose(false, "")
    }
    pub fn choose_save(&mut self, current: Option<&str>) -> Option<String> {
        self.choose(true, current.unwrap_or_default())
    }
    pub fn write(&mut self, path: &str) -> bool {
        if let Some(owner) = self.find(path) {
            if owner != self.active() {
                self.warning(0, "");
                return false;
            }
            if !unsafe { ui_disk_matches(self.0) } && !unsafe { ui_confirm_overwrite(self.0) } {
                return false;
            }
        }
        unsafe { ui_write(self.0, path.into()) }
    }
    pub fn saved(&mut self, path: &str) {
        unsafe { ui_saved(self.0, path.into()) }
    }
    pub fn show_document(&mut self, path: Option<&str>, text: &[u8], bom: bool) {
        unsafe {
            ui_show_document(
                self.0,
                path.unwrap_or_default().into(),
                text.into(),
                eol(text),
                bom,
            )
        }
    }
    pub fn active(&self) -> usize {
        unsafe { ui_active(self.0) as usize }
    }
    pub fn select(&mut self, index: usize) {
        unsafe { ui_select(self.0, index as i32) }
    }
    pub fn find(&self, path: &str) -> Option<usize> {
        usize::try_from(unsafe { ui_find(self.0, path.into()) }).ok()
    }
    pub fn duplicate(&mut self) {
        unsafe { ui_duplicate(self.0) }
    }
    fn warning(&self, code: i32, detail: &str) {
        unsafe {
            ui_file_warning(self.0, code, detail.into());
        }
    }
    pub fn rename(&mut self) -> bool {
        let reply = unsafe { ui_rename_prompt(self.0) };
        if reply.data.is_null() {
            return false;
        }
        let name = unsafe { reply.text() }.to_owned();
        if !files::valid(&name) {
            self.warning(1, "");
            return false;
        }
        let Some(path) = self.path() else {
            unsafe {
                ui_rebind(self.0, "".into(), name.as_str().into());
            }
            return true;
        };
        let old = std::path::Path::new(&path);
        if old.file_name() == Some(std::ffi::OsStr::new(&name)) {
            return true;
        }
        let dest = old.with_file_name(name);
        let target = dest.to_string_lossy();
        if self.find(&target).is_some_and(|i| i != self.active()) {
            self.warning(0, "");
            return false;
        }
        if let Err(problem) = files::transfer(old, &dest, true) {
            self.warning(2, &problem);
            return false;
        }
        unsafe {
            ui_rebind(self.0, path.as_str().into(), target.as_ref().into());
        }
        true
    }
    pub fn confirm_close_all(&mut self) -> bool {
        unsafe { ui_confirm_close_all(self.0) }
    }
    pub fn close_tab(&mut self) {
        unsafe { ui_close(self.0) }
    }
    pub fn open_error(&mut self, error: &OpenError) {
        let (kind, detail) = match error {
            OpenError::Io(e) => (ErrorKind::Io, e.to_string()),
            OpenError::InvalidUtf8 | OpenError::Pdf => (ErrorKind::InvalidUtf8, String::new()),
            OpenError::NotRegular => (ErrorKind::NotRegular, String::new()),
            OpenError::TooLarge => (ErrorKind::TooLarge, String::new()),
        };
        unsafe { ui_open_error(self.0, kind, detail.as_str().into()) }
    }
}

pub fn run(state: &mut Editor) -> i32 {
    extern "C" fn dispatch(state: *mut c_void, window: *mut c_void, action: Action) -> bool {
        // ui_run keeps the window alive and blocks re-entry into this callback.
        unsafe { (*state.cast::<Editor>()).handle(&mut View(window), action) }
    }
    unsafe {
        ui_run(
            (state as *mut Editor).cast(),
            dispatch,
            include_bytes!("../locales/translations/leditor_en.qm")
                .as_slice()
                .into(),
            include_bytes!("../locales/translations/leditor_pt_BR.qm")
                .as_slice()
                .into(),
            include_bytes!("../locales/translations/leditor_es.qm")
                .as_slice()
                .into(),
            env!("CARGO_PKG_VERSION").into(),
        )
    }
}
