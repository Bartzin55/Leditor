// SPDX-License-Identifier: GPL-3.0-or-later
//! A single extension policy for document tabs and the file tree.
use super::Bytes;
use std::{collections::HashSet, sync::LazyLock};

static SOURCE: LazyLock<HashSet<String>> = LazyLock::new(|| {
    include_str!("../../assets/icons/extensions.txt")
        .split(',')
        .map(|s| s.trim().trim_start_matches('.').to_ascii_lowercase())
        .filter(|ext| !ext.is_empty())
        .collect()
});

macro_rules! icons {
    ($($id:ident => $file:literal),+ $(,)?) => {
        #[repr(usize)]
        #[derive(Debug, PartialEq, Eq)]
        enum Icon { $($id),+ }
        const PNGS: &[&[u8]] = &[$(include_bytes!(concat!("../../assets/icons/", $file, ".png"))),+];
    };
}

icons! {
    Closed => "folder-closed",
    Open => "folder-open",
    Text => "text",
    Code => "source-code",
    Image => "image",
    Pdf => "pdf",
    Audio => "audio",
    Video => "video",
    Archive => "compressed-archive",
    Shell => "sh-ps1-bat",
    Generic => "generic",
}

fn classify(extension: &str) -> Icon {
    match extension.to_ascii_lowercase().as_str() {
        "txt" | "md" | "markdown" | "log" | "rst" | "csv" | "tsv" | "text" => Icon::Text,
        "png" | "jpg" | "jpeg" => Icon::Image,
        "pdf" => Icon::Pdf,
        "mp3" | "wav" | "ogg" | "flac" | "aac" | "m4a" | "opus" | "wma" | "aiff" => Icon::Audio,
        "mp4" | "avi" | "webm" | "mov" | "mkv" | "m4v" | "wmv" | "mpeg" | "mpg" | "flv" => {
            Icon::Video
        }
        "zip" | "rar" | "tar" | "7z" | "gz" | "bz2" | "xz" | "zst" | "tgz" | "tbz2" | "txz"
        | "lz" | "lzma" => Icon::Archive,
        "sh" | "ps1" | "bat" | "cmd" | "bash" | "zsh" | "fish" => Icon::Shell,
        ext if SOURCE.contains(ext) => Icon::Code,
        _ => Icon::Generic,
    }
}

// Return borrowed, embedded PNGs. After startup only the index crosses the FFI.
#[no_mangle]
extern "C" fn ed_icon_png(index: usize) -> Bytes {
    PNGS.get(index).copied().unwrap_or_default().into()
}

#[no_mangle]
unsafe extern "C" fn ed_file_icon(extension: Bytes) -> usize {
    classify(extension.text()) as usize
}

#[no_mangle]
extern "C" fn ed_folder_icon(open: bool) -> usize {
    (if open { Icon::Open } else { Icon::Closed }) as usize
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn entire_source_list_is_case_insensitive() {
        assert!(SOURCE.contains("cs"));
        for suffix in SOURCE.iter() {
            assert_eq!(
                classify(&suffix.to_ascii_uppercase()),
                Icon::Code,
                "{suffix}"
            );
        }
    }

    #[test]
    fn distinct_embedded_icons() {
        for (ext, icon) in [
            ("Md", Icon::Text),
            ("txt", Icon::Text),
            ("JPEG", Icon::Image),
            ("pDf", Icon::Pdf),
            ("wav", Icon::Audio),
            ("webM", Icon::Video),
            ("7z", Icon::Archive),
            ("PS1", Icon::Shell),
            ("", Icon::Generic),
            ("unknown", Icon::Generic),
        ] {
            assert_eq!(classify(ext), icon);
        }
        assert_ne!(ed_folder_icon(false), ed_folder_icon(true));
        assert_eq!(PNGS.len(), 11);
        assert!(PNGS.iter().all(|p| p.starts_with(b"\x89PNG\r\n\x1a\n")));
        assert_eq!(ed_icon_png(PNGS.len()).len, 0);
    }
}
