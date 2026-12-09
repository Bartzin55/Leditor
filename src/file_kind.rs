// SPDX-License-Identifier: GPL-3.0-or-later
//! Qt supplies MIME database observations. Keep the editor's compatibility
//! policy and human-readable extension names in one place.
use crate::engine::Bytes;
#[repr(C)]
struct Mime {
    name: Bytes,
    plain: bool,
    zip: bool,
    unknown: bool,
}
extern "C" {
    fn ui_mime(path: Bytes, sample: Bytes, extension: bool) -> Mime;
}
fn binary_type(mime: &str, plain: bool, zip: bool) -> bool {
    mime.starts_with("audio/")
        || mime.starts_with("video/")
        || (mime.starts_with("image/") && !mime.contains("svg") && !plain)
        || zip
        || matches!(
            mime,
            "application/pdf"
                | "application/x-tar"
                | "application/gzip"
                | "application/x-7z-compressed"
                | "application/vnd.rar"
                | "application/x-executable"
                | "application/x-sharedlib"
        )
}
pub(crate) fn binary(path: &str, bytes: &[u8]) -> bool {
    // ui_mime owns the name until the next query on the GUI thread.
    unsafe {
        let mut mime = ui_mime(path.into(), bytes.into(), false);
        let name = mime.name.text();
        if mime.plain || name.contains("xml") || name.contains("svg") {
            return false;
        }
        if name == "application/octet-stream" && bytes.contains(&0) {
            mime = ui_mime(path.into(), bytes.into(), true);
            if mime.unknown && bytes.iter().filter(|&&b| b == 0).count() * 8 >= bytes.len() {
                return true;
            }
        }
        binary_type(mime.name.text(), mime.plain, mime.zip)
    }
}
#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn binary_kinds_keep_svg_editable() {
        assert!(!binary_type("image/svg+xml", false, false));
        assert!(binary_type("image/png", false, false));
        assert!(binary_type("application/custom-archive", false, true));
        assert!(!binary_type("application/octet-stream", false, false));
    }
}
