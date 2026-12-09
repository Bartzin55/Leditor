// SPDX-License-Identifier: GPL-3.0-or-later
//! Recovery policy. Qt encodes the existing CBOR format, supplies widget
//! snapshots and performs atomic writes. No borrowed document data survives
//! a mutation, tab switch or return to the event loop.
use crate::engine::{messages::*, Bytes, Sci};
use std::ffi::c_void;
type Window = *mut c_void;
type Area = *mut c_void;
#[repr(C)]
struct StoredTab {
    path: Bytes,
    alias: Bytes,
    draft: Bytes,
    base: Bytes,
    eol: i32,
    zoom: i32,
    anchor: i64,
    caret: i64,
    has_draft: bool,
    bom: bool,
    unsupported: bool,
}
#[repr(C)]
struct OpenTab {
    sci: Sci,
    content: Bytes,
    hash: Bytes,
    unsupported: bool,
}
#[repr(C)]
struct AutoSave {
    enabled: bool,
    recovery: bool,
    named: bool,
    unsupported: bool,
    dirty: bool,
    trim: bool,
    deferred: bool,
    typing: bool,
}
extern "C" {
    fn ui_restore_open(w: Window, path: Bytes) -> bool;
    fn ui_restore_new(w: Window, unsupported: bool);
    fn ui_restore_snapshot(w: Window) -> OpenTab;
    fn ui_restore_bom(w: Window, value: bool);
    fn ui_restore_base(w: Window, base: Bytes, conflict: bool);
    fn ui_restore_name(w: Window, alias: Bytes);
    fn ui_restore_zoom(w: Window, zoom: i32);
    fn ui_restore_schedule(w: Window);
    fn ui_close(w: Window);
    fn ui_auto_trimmed(area: Area, line: i32);
    fn ui_auto_write(w: Window, area: Area);
    fn ed_trim(s: Sci, typing: bool) -> i32;
}
#[no_mangle]
unsafe extern "C" fn ed_autosave(w: Window, area: Area, sci: Sci, state: AutoSave) {
    if state.unsupported || !state.enabled || (!state.named && !state.recovery) {
        return;
    }
    if state.trim && (state.dirty || state.deferred) {
        let deferred = ed_trim(sci, state.typing);
        ui_auto_trimmed(area, deferred);
    }
    if state.named && sci.get(SCI_GETMODIFY) != 0 {
        ui_auto_write(w, area);
    }
}
#[no_mangle]
unsafe extern "C" fn ed_restore_tab(w: Window, tab: StoredTab) -> bool {
    let path = std::str::from_utf8_unchecked(tab.path.as_slice());
    if path.is_empty() && tab.unsupported {
        ui_restore_new(w, true);
        ui_restore_name(w, tab.alias);
    } else if tab.has_draft {
        let mut reopened = !path.is_empty() && ui_restore_open(w, tab.path);
        if reopened && ui_restore_snapshot(w).unsupported {
            ui_close(w);
            reopened = false;
        }
        if !reopened {
            ui_restore_new(w, false);
        }
        let doc = ui_restore_snapshot(w);
        let draft = tab.draft.as_slice();
        let changed = doc.content.as_slice() != draft;
        let conflict = doc.hash.as_slice() != tab.base.as_slice();
        if !reopened || changed {
            ui_restore_bom(w, tab.bom);
        }
        doc.sci
            .call(SCI_SETEOLMODE, tab.eol.clamp(0, 2) as isize, 0);
        if reopened && changed {
            ui_restore_base(w, tab.base, conflict);
        }
        if changed {
            doc.sci.replace(0, doc.sci.get(SCI_GETLENGTH), draft);
        }
        if !reopened {
            let fallback = std::path::Path::new(path)
                .file_name()
                .and_then(|n| n.to_str())
                .unwrap_or("");
            let alias = if tab.alias.as_slice().is_empty() {
                fallback.as_bytes().into()
            } else {
                tab.alias
            };
            ui_restore_name(w, alias);
        } else if doc.sci.get(SCI_GETMODIFY) != 0 && !(changed && conflict) {
            ui_restore_schedule(w);
        }
    } else if path.is_empty() || !ui_restore_open(w, tab.path) {
        return false;
    }
    ui_restore_zoom(w, tab.zoom.clamp(5, 800));
    let sci = ui_restore_snapshot(w).sci;
    let len = sci.get(SCI_GETLENGTH) as i64;
    sci.call(
        SCI_SETSEL,
        tab.anchor.clamp(0, len) as isize,
        tab.caret.clamp(0, len) as isize,
    );
    true
}
