use gtk::{cairo, pango, prelude::*};
use vt100::{Color, Screen};

fn rgb(color: Color, default: u32, light: bool) -> u32 {
    const DARK: [u32; 16] = [
        0x252525, 0xcd4949, 0x59aa68, 0xd4aa51, 0x558acc, 0xad72bf, 0x54acb7, 0xd0d0d0, 0x757575,
        0xff7373, 0x82d991, 0xf1d17c, 0x86b7ef, 0xd99dea, 0x84d8df, 0xffffff,
    ];
    const LIGHT: [u32; 16] = [
        0x202124, 0xa52232, 0x23652f, 0x805800, 0x215b99, 0x833583, 0x086870, 0x555b63, 0x636871,
        0xc12340, 0x25753b, 0x926200, 0x125fb3, 0x99439b, 0x007682, 0x727780,
    ];
    match color {
        Color::Default => default,
        Color::Rgb(r, g, b) => u32::from_be_bytes([0, r, g, b]),
        Color::Idx(i) if i < 16 => (if light { &LIGHT } else { &DARK })[i as usize],
        Color::Idx(i) if i >= 232 => (8 + 10 * u32::from(i - 232)) * 0x010101,
        Color::Idx(i) => {
            let i = i - 16;
            let levels = [0, 95, 135, 175, 215, 255];
            u32::from_be_bytes([
                0,
                levels[(i / 36) as usize],
                levels[(i / 6 % 6) as usize],
                levels[(i % 6) as usize],
            ])
        }
    }
}
fn ink(cr: &cairo::Context, rgb: u32) {
    cr.set_source_rgb(
        ((rgb >> 16) & 255) as f64 / 255.,
        ((rgb >> 8) & 255) as f64 / 255.,
        (rgb & 255) as f64 / 255.,
    );
}
pub fn metrics(area: &gtk::DrawingArea) -> (i32, i32) {
    let layout = area.create_pango_layout(Some("M"));
    layout.set_font_description(Some(&pango::FontDescription::from_string("Monospace 11")));
    layout.pixel_size()
}
pub fn draw(
    area: &gtk::DrawingArea,
    cr: &cairo::Context,
    screen: &Screen,
    cell: (i32, i32),
    light: bool,
) {
    let (background, foreground) = if light {
        (0xffffff, 0x202124)
    } else {
        (0x17191c, 0xe6e6e6)
    };
    let (w, h) = cell;
    let layout = area.create_pango_layout(None);
    let mut font = pango::FontDescription::from_string("Monospace 11");
    ink(cr, background);
    let _ = cr.paint();
    let (rows, cols) = screen.size();
    for y in 0..rows {
        for x in 0..cols {
            let Some(c) = screen.cell(y, x) else { continue };
            if c.is_wide_continuation() {
                continue;
            }
            let mut fg = rgb(c.fgcolor(), foreground, light);
            let mut bg = rgb(c.bgcolor(), background, light);
            if c.inverse() {
                std::mem::swap(&mut fg, &mut bg)
            }
            let left = f64::from(i32::from(x) * w);
            let top = f64::from(i32::from(y) * h);
            let width = f64::from(if c.is_wide() { 2 * w } else { w });
            if bg != background {
                ink(cr, bg);
                cr.rectangle(left, top, width, f64::from(h));
                let _ = cr.fill();
            }
            if c.has_contents() {
                font.set_weight(if c.bold() {
                    pango::Weight::Bold
                } else {
                    pango::Weight::Normal
                });
                font.set_style(if c.italic() {
                    pango::Style::Italic
                } else {
                    pango::Style::Normal
                });
                layout.set_font_description(Some(&font));
                layout.set_text(c.contents());
                ink(cr, fg);
                cr.move_to(left, top);
                pangocairo::functions::show_layout(cr, &layout);
            }
            if c.underline() {
                ink(cr, fg);
                cr.rectangle(left, top + f64::from(h - 2), width, 1.);
                let _ = cr.fill();
            }
        }
    }
    if !screen.hide_cursor() && screen.scrollback() == 0 {
        let (y, x) = screen.cursor_position();
        ink(cr, foreground);
        cr.rectangle(
            f64::from(i32::from(x) * w),
            f64::from(i32::from(y) * h),
            2.,
            f64::from(h),
        );
        let _ = cr.fill();
    }
}
