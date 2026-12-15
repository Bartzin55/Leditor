// SPDX-License-Identifier: GPL-3.0-or-later
use std::{
    fs,
    io::{self, Read},
    path::Path,
};

const BOM: &[u8] = b"\xef\xbb\xbf";

#[derive(Default)]
pub struct Document {
    pub path: Option<String>,
    pub bom: bool,
}

#[derive(Debug)]
pub enum OpenError {
    Io(io::Error),
    InvalidUtf8,
    Pdf,
    NotRegular,
    TooLarge,
}

pub struct Loaded {
    pub meta: Document,
    bytes: Vec<u8>,
}

impl Loaded {
    pub fn open(path: String) -> Result<Self, OpenError> {
        let file = Path::new(&path);
        if !fs::metadata(file).map_err(OpenError::Io)?.is_file() {
            return Err(OpenError::NotRegular);
        }
        let mut handle = fs::File::open(file).map_err(OpenError::Io)?;
        let meta = handle.metadata().map_err(OpenError::Io)?;
        if !meta.is_file() {
            return Err(OpenError::NotRegular);
        }
        let mut bytes = Vec::new();
        (&mut handle)
            .take(16_384)
            .read_to_end(&mut bytes)
            .map_err(OpenError::Io)?;
        // Route even ASCII-only or damaged PDFs away from writable text tabs.
        if file
            .extension()
            .is_some_and(|ext| ext.eq_ignore_ascii_case("pdf"))
            || bytes.starts_with(b"%PDF-")
        {
            return Err(OpenError::Pdf);
        }
        if crate::file_kind::binary(&path, &bytes) {
            return Err(OpenError::InvalidUtf8);
        }
        let limit = i32::MAX as u64;
        if meta.len() >= limit {
            return Err(OpenError::TooLarge);
        }
        handle
            .take(limit - bytes.len() as u64)
            .read_to_end(&mut bytes)
            .map_err(OpenError::Io)?;
        Self::from_bytes(path, bytes)
    }

    fn from_bytes(path: String, bytes: Vec<u8>) -> Result<Self, OpenError> {
        if bytes.len() >= i32::MAX as usize {
            return Err(OpenError::TooLarge);
        }
        std::str::from_utf8(&bytes).map_err(|_| OpenError::InvalidUtf8)?;
        Ok(Self {
            meta: Document {
                path: Some(path),
                bom: bytes.starts_with(BOM),
            },
            bytes,
        })
    }

    pub fn text(&self) -> &[u8] {
        if self.meta.bom {
            &self.bytes[BOM.len()..]
        } else {
            &self.bytes
        }
    }
}

// Select the mode for a newly typed newline. Existing line endings stay intact.
pub fn eol(text: &[u8]) -> i32 {
    match text.iter().position(|&b| b == b'\r' || b == b'\n') {
        Some(i) if text[i..].starts_with(b"\r\n") => 0,
        Some(i) if text[i] == b'\r' => 1,
        Some(_) => 2,
        None if cfg!(windows) => 0,
        None => 2,
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn utf8_round_trip_keeps_original_bytes() {
        for original in [
            b"".as_slice(),
            "ação例🙂".as_bytes(),
            b"\xef\xbb\xbf",
            b"\xef\xbb\xbfhello\0\r\nworld\nend\r",
        ] {
            let loaded = Loaded::from_bytes("example.txt".into(), original.into()).unwrap();
            let mut saved = Vec::new();
            if loaded.meta.bom {
                saved.extend_from_slice(BOM);
            }
            saved.extend_from_slice(loaded.text());
            assert_eq!(saved, original);
            assert_eq!(loaded.meta.bom, original.starts_with(BOM));
        }
    }

    #[test]
    fn invalid_utf8_is_rejected_instead_of_replaced() {
        assert!(matches!(
            Loaded::from_bytes("broken.txt".into(), vec![0xff]),
            Err(OpenError::InvalidUtf8)
        ));
    }

    #[test]
    fn first_newline_controls_future_input() {
        assert_eq!(eol(b"a\r\nb\n"), 0);
        assert_eq!(eol(b"a\rb\r\n"), 1);
        assert_eq!(eol(b"a\nb\r"), 2);
        assert_eq!(eol(b""), if cfg!(windows) { 0 } else { 2 });
    }
}
