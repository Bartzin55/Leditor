// SPDX-License-Identifier: GPL-3.0-or-later
//! The standalone executable carries the original font bytes and their OFL notices.
//! No installation path, network connection or source checkout is required at runtime.
use super::Bytes;

macro_rules! font {
    ($dir:literal, $name:literal) => {
        (
            $name,
            include_bytes!(concat!("../../assets/fonts/", $dir, "/", $name)).as_slice(),
            include_bytes!(concat!("../../assets/fonts/", $dir, "/OFL.txt")).as_slice(),
        )
    };
}

const FONTS: &[(&str, &[u8], &[u8])] = &[
    font!("anonymouspro", "AnonymousPro-Regular.ttf"),
    font!("cousine", "Cousine-Regular.ttf"),
    font!("firacode", "FiraCode-Regular.ttf"),
    font!("firamono", "FiraMono-Regular.ttf"),
    font!("ibmplexmono", "IBMPlexMono-Regular.ttf"),
    font!("inconsolata", "Inconsolata-Regular.ttf"),
    font!("jetbrainsmono", "JetBrainsMono-Regular.ttf"),
    font!("robotomono", "RobotoMono-Regular.ttf"),
    font!("sourcecodepro", "SourceCodePro-Regular.otf"),
    font!("spacemono", "SpaceMono-Regular.ttf"),
];

#[repr(C)]
struct FontAsset {
    name: Bytes,
    data: Bytes,
    license: Bytes,
}

#[no_mangle]
extern "C" fn ed_font_asset(index: usize) -> FontAsset {
    let &(name, data, license) = FONTS.get(index).unwrap_or(&("", &[], &[]));
    FontAsset {
        name: name.into(),
        data: data.into(),
        license: license.into(),
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn bundled_files_have_matching_licenses() {
        assert_eq!(FONTS.len(), 10);
        for &(name, data, license) in FONTS {
            assert!(name.ends_with(".ttf") || name.ends_with(".otf"));
            assert!(data.starts_with(b"OTTO") || data.starts_with(&[0, 1, 0, 0]));
            assert!(std::str::from_utf8(license)
                .unwrap()
                .contains("SIL OPEN FONT LICENSE"));
        }
    }
}
