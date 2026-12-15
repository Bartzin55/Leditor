// SPDX-License-Identifier: GPL-3.0-or-later
use super::{Bytes, Dimensions, Terminal};
use alacritty_terminal::term::{cell::Flags, color::Colors};
use alacritty_terminal::vte::ansi::{Color, CursorShape, Rgb};
use std::ffi::c_void;

const DARK: [u32; 16] = [
    0x191919, 0xf07178, 0x83d787, 0xffd866, 0x59aaff, 0xd896fa, 0x65d9dc, 0xe0e0e0, 0x888888,
    0xff9298, 0xabed98, 0xffea91, 0x95caff, 0xe5b1ff, 0x99f1f3, 0xffffff,
];
const LIGHT: [u32; 16] = [
    0x16191e, 0xb01f38, 0x126631, 0x855600, 0x10559b, 0x813a9c, 0x056670, 0xc4c8d0, 0x565d68,
    0xd03549, 0x148445, 0xa37505, 0x2177ca, 0x9d46bd, 0x067e8c, 0xffffff,
];

fn palette(index: usize, dark: bool) -> u32 {
    let base = if dark { DARK } else { LIGHT };
    match index {
        0..=15 => base[index],
        16..=231 => {
            let i = index as u32 - 16;
            let v = [0, 95, 135, 175, 215, 255];
            let level = |n: u32| v[(n % 6) as usize];
            (level(i / 36) << 16) | (level(i / 6) << 8) | level(i)
        }
        232..=255 => (8 + (index as u32 - 232) * 10) * 0x010101,
        257 => {
            if dark {
                0x121212
            } else {
                0xffffff
            }
        }
        259..=266 => base[index - 259],
        _ => {
            if dark {
                0xf2f2f2
            } else {
                0x20242a
            }
        }
    }
}

pub(super) fn rgb(i: usize, dark: bool) -> Rgb {
    let [_, r, g, b] = palette(i, dark).to_be_bytes();
    Rgb { r, g, b }
}

fn resolve(color: Color, overrides: &Colors, dark: bool) -> u32 {
    let pack = |Rgb { r, g, b }| u32::from_be_bytes([0, r, g, b]);
    let idx = match color {
        Color::Spec(c) => return pack(c),
        Color::Named(n) => n as usize,
        Color::Indexed(n) => n as usize,
    };
    overrides[idx].map_or_else(|| palette(idx, dark), pack)
}

#[repr(C)]
struct Glyph {
    text: Bytes,
    fg: u32,
    bg: u32,
    x: u16,
    y: u16,
    wide: bool,
    bold: bool,
    italic: bool,
    underline: bool,
    dim: bool,
    selected: bool,
    cursor: bool,
}

#[repr(C)]
struct Viewport {
    history: i32,
    offset: i32,
}

// The callback draws synchronously and never dispatches events or retains
// text pointers. Unstyled blank cells are covered by the viewport fill.
#[no_mangle]
extern "C" fn ed_term_draw(
    t: &mut Terminal,
    dark: bool,
    ctx: *mut c_void,
    draw: extern "C" fn(*mut c_void, Glyph),
) -> Viewport {
    t.dark = dark;
    let term = t.grid.lock();
    let frame = term.renderable_content();
    let mut text = String::with_capacity(8);
    for indexed in frame.display_iter {
        let (point, cell) = (indexed.point, indexed.cell);
        let flags = cell.flags;
        if flags.contains(Flags::WIDE_CHAR_SPACER) {
            continue;
        }
        let cursor = point == frame.cursor.point && frame.cursor.shape != CursorShape::Hidden;
        let selected = frame.selection.as_ref().is_some_and(|s| s.contains(point));
        let mut fg = resolve(cell.fg, frame.colors, dark);
        let mut bg = resolve(cell.bg, frame.colors, dark);
        if flags.contains(Flags::INVERSE) {
            std::mem::swap(&mut fg, &mut bg);
        }
        let underline = flags.intersects(Flags::ALL_UNDERLINES);
        if !cursor && !selected && !underline && cell.c == ' ' && bg == palette(257, dark) {
            continue;
        }
        text.clear();
        if !flags.contains(Flags::HIDDEN) {
            text.push(cell.c);
            if let Some(extra) = cell.zerowidth() {
                text.extend(extra);
            }
        }
        draw(
            ctx,
            Glyph {
                text: text.as_str().into(),
                fg,
                bg,
                x: point.column.0 as u16,
                y: (point.line.0 + frame.display_offset as i32) as u16,
                wide: flags.contains(Flags::WIDE_CHAR),
                bold: flags.contains(Flags::BOLD),
                italic: flags.contains(Flags::ITALIC),
                underline,
                dim: flags.contains(Flags::DIM),
                selected,
                cursor,
            },
        );
    }
    Viewport {
        history: term.history_size() as i32,
        offset: frame.display_offset as i32,
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn color_cube_greyscale_and_theme() {
        assert_eq!(palette(196, true), 0xff0000);
        assert_eq!(palette(232, true), 0x080808);
        assert_ne!(palette(257, false), palette(257, true));
        let c = Color::Spec(Rgb { r: 1, g: 2, b: 3 });
        assert_eq!(resolve(c, &Colors::default(), false), 0x010203);
    }
}
