// SPDX-License-Identifier: GPL-3.0-or-later
use super::*;
#[repr(C)]
#[derive(Clone, Copy)]
struct Margin {
    first: i32,
    last: i32,
    active: i32,
}
// Return updated bounds by value: Scintilla can notify the widget while we paint.
#[no_mangle]
extern "C" fn ed_numbers(s: Sci, old: Margin, normal: isize, active_style: isize) -> Margin {
    let visible = s.get(SCI_GETFIRSTVISIBLELINE);
    let first = s.at(SCI_DOCLINEFROMVISIBLE, visible) as i32;
    let last = s
        .at(
            SCI_DOCLINEFROMVISIBLE,
            visible + s.get(SCI_LINESONSCREEN) + 1,
        )
        .min(s.get(SCI_GETLINECOUNT) - 1) as i32;
    let active = s.at(SCI_LINEFROMPOSITION, s.get(SCI_GETCURRENTPOS)) as i32;
    if (first, last, active) == (old.first, old.last, old.active) {
        return old;
    }
    for line in first..=last {
        if old.first >= 0
            && (old.first..=old.last).contains(&line)
            && (line == active) == (line == old.active)
        {
            continue;
        }
        let text = format!("{}\0", i64::from(line) + 1);
        s.call(SCI_MARGINSETTEXT, line as isize, text.as_ptr() as isize);
        s.call(
            SCI_MARGINSETSTYLE,
            line as isize,
            if line == active { active_style } else { normal },
        );
    }
    Margin {
        first,
        last,
        active,
    }
}
#[repr(C)]
#[derive(Clone, Copy)]
struct Widths {
    widest_line: i32,
    widest: i32,
    first: i32,
    last: i32,
    full: bool,
}
fn line_width(s: Sci, line: i32) -> isize {
    let i = line as isize;
    let start = s.at(SCI_POSITIONFROMLINE, i);
    let end = s.at(SCI_GETLINEENDPOSITION, i);
    s.call(SCI_POINTXFROMPOSITION, 0, end) - s.call(SCI_POINTXFROMPOSITION, 0, start)
}
#[no_mangle]
extern "C" fn ed_width_hint(s: Sci, cache: Widths) {
    if s.get(SCI_GETWRAPMODE) == 0 && (cache.widest_line as isize) < s.get(SCI_GETLINECOUNT) {
        s.at(
            SCI_SETSCROLLWIDTH,
            (line_width(s, cache.widest_line) + 1).max(1),
        );
    }
}
#[no_mangle]
extern "C" fn ed_measure(s: Sci, mut cache: Widths) -> Widths {
    if s.get(SCI_GETWRAPMODE) != 0 {
        return cache;
    }
    let last = (s.get(SCI_GETLINECOUNT) - 1) as i32;
    if !cache.full && (cache.first..=cache.last).contains(&cache.widest_line) {
        cache.full = line_width(s, cache.widest_line) < cache.widest as isize;
    }
    if cache.full {
        cache.first = 0;
        cache.last = last;
        cache.widest = 0;
        cache.widest_line = 0;
    }
    for line in cache.first..=cache.last.min(last) {
        let w = line_width(s, line) as i32;
        if w >= cache.widest {
            cache.widest = w;
            cache.widest_line = line;
        }
    }
    s.at(SCI_SETSCROLLWIDTH, (cache.widest as isize + 1).max(1));
    Widths {
        full: false,
        first: i32::MAX,
        last: 0,
        ..cache
    }
}
#[repr(C)]
struct Wheel {
    percent: i32,
    remainder: f64,
    snap: bool,
}
#[no_mangle]
extern "C" fn ed_wheel(percent: i32, remainder: f64, pixels: i32, angle: i32) -> Wheel {
    let delta = if pixels != 0 {
        f64::from(pixels) / 12.0
    } else {
        f64::from(angle) / 24.0
    };
    let steps = delta + remainder;
    let next = percent.saturating_add(steps as i32).clamp(5, 800);
    let snap = (percent < 100 && next >= 100) || (percent > 100 && next <= 100);
    Wheel {
        percent: if snap { 100 } else { next },
        remainder: if snap { 0.0 } else { steps.fract() },
        snap,
    }
}
