// SPDX-License-Identifier: GPL-3.0-or-later
//! Synchronous operations on the active Scintilla document. Qt owns the widget
//! and dispatches messages on its GUI thread. No widget pointer is retained.
mod edits;
pub(crate) mod files;
mod fonts;
mod format;
mod icons;
pub(crate) mod messages;
mod navigation;
mod ruler;
mod search;
mod stats;
mod syntax;
mod transform;
mod viewport;
use messages::*;
use std::ffi::c_void;

#[repr(C)]
#[derive(Clone, Copy)]
pub struct Sci {
    widget: *const c_void,
    read: extern "C" fn(*const c_void, isize, isize, *mut u8, bool),
    send: extern "C" fn(*const c_void, u32, isize, isize) -> isize,
}
impl Sci {
    pub(crate) fn call(self, msg: u32, w: isize, l: isize) -> isize {
        (self.send)(self.widget, msg, w, l)
    }
    pub(crate) fn get(self, msg: u32) -> isize {
        self.call(msg, 0, 0)
    }
    fn at(self, msg: u32, w: isize) -> isize {
        self.call(msg, w, 0)
    }
    fn goto(self, pos: isize) {
        self.at(SCI_GOTOPOS, pos);
        self.get(SCI_SCROLLCARET);
    }
    pub(crate) fn replace(self, start: isize, end: isize, bytes: &[u8]) {
        self.at(SCI_SETTARGETSTART, start);
        self.at(SCI_SETTARGETEND, end);
        self.call(
            SCI_REPLACETARGET,
            bytes.len() as isize,
            bytes.as_ptr() as isize,
        );
    }
}

#[repr(C)]
#[derive(Clone, Copy)]
pub struct Bytes {
    pub(crate) data: *const u8,
    pub(crate) len: usize,
}
impl Bytes {
    // Caller keeps the Qt buffer alive during the enclosing FFI call.
    pub(crate) unsafe fn as_slice(&self) -> &[u8] {
        if self.len == 0 {
            &[]
        } else {
            std::slice::from_raw_parts(self.data, self.len)
        }
    }
}

impl Sci {
    fn bytes(self, start: isize, end: isize) -> Vec<u8> {
        let size = (end - start) as usize;
        let mut bytes = vec![0; size + 1];
        (self.read)(self.widget, start, end, bytes.as_mut_ptr(), false);
        bytes.truncate(size);
        bytes
    }
}
impl From<&[u8]> for Bytes {
    fn from(s: &[u8]) -> Self {
        Self {
            data: s.as_ptr(),
            len: s.len(),
        }
    }
}

impl From<&str> for Bytes {
    fn from(text: &str) -> Self {
        text.as_bytes().into()
    }
}

impl Bytes {
    pub(crate) fn owned(value: String) -> Self {
        let bytes = value.into_bytes().into_boxed_slice();
        Self {
            len: bytes.len(),
            data: Box::into_raw(bytes) as *const u8,
        }
    }
    pub(crate) unsafe fn text(&self) -> &str {
        // QString::toUtf8, or a string previously returned by Rust.
        std::str::from_utf8_unchecked(self.as_slice())
    }
}
