// SPDX-License-Identifier: GPL-3.0-or-later
//! Qt supplies locale collation and Unicode word/grapheme boundaries. Rust
//! owns the ordering, selection ranges, replacement order and undo transaction.
use super::*;
use std::cmp::Ordering;
type Emit = extern "C" fn(*mut c_void, Bytes);
#[repr(C)]
struct Locale {
    collator: *mut c_void,
    compare: extern "C" fn(*mut c_void, Bytes, Bytes) -> i32,
    segments: extern "C" fn(Bytes, *mut c_void, Emit),
    capitalize: extern "C" fn(Bytes, bool, *mut c_void, Emit),
}
impl Locale {
    fn order(&self, a: &[u8], b: &[u8]) -> Ordering {
        (self.compare)(self.collator, a.into(), b.into()).cmp(&0)
    }
}
extern "C" fn collect_segment(context: *mut c_void, part: Bytes) {
    // Qt calls back synchronously, with byte storage valid for this call.
    unsafe {
        (*context.cast::<Vec<Vec<u8>>>()).push(part.as_slice().to_vec());
    }
}
extern "C" fn collect_text(context: *mut c_void, part: Bytes) {
    unsafe {
        (*context.cast::<Vec<u8>>()).extend_from_slice(part.as_slice());
    }
}
#[no_mangle]
extern "C" fn ed_sort_lines(s: Sci, locale: Locale) {
    if s.get(SCI_GETSELECTIONEMPTY) != 0 {
        return;
    }
    let rect = s.get(SCI_SELECTIONISRECTANGLE) != 0;
    let (a, b) = if rect {
        let a = s.get(SCI_GETRECTANGULARSELECTIONANCHOR);
        let b = s.get(SCI_GETRECTANGULARSELECTIONCARET);
        (a.min(b), a.max(b))
    } else {
        (s.get(SCI_GETSELECTIONSTART), s.get(SCI_GETSELECTIONEND))
    };
    let first = s.at(SCI_LINEFROMPOSITION, a);
    let last = s.at(SCI_LINEFROMPOSITION, if rect { b } else { b - 1 });
    if last <= first {
        return;
    }
    let mut lines = Vec::new();
    let mut endings = Vec::new();
    for i in first..=last {
        let start = s.at(SCI_POSITIONFROMLINE, i);
        let end = s.at(SCI_GETLINEENDPOSITION, i);
        lines.push(s.bytes(start, end));
        if i < last {
            endings.push(s.bytes(end, s.at(SCI_POSITIONFROMLINE, i + 1)));
        }
    }
    let mut order: Vec<_> = (0..lines.len()).collect();
    order.sort_by(|&a, &b| locale.order(&lines[a], &lines[b]));
    if order.iter().copied().eq(0..lines.len()) {
        return;
    }
    let mut result = Vec::new();
    for (slot, &index) in order.iter().enumerate() {
        result.extend_from_slice(&lines[index]);
        if let Some(eol) = endings.get(slot) {
            result.extend_from_slice(eol);
        }
    }
    let start = s.at(SCI_POSITIONFROMLINE, first);
    let end = s.at(SCI_GETLINEENDPOSITION, last);
    s.get(SCI_BEGINUNDOACTION);
    s.replace(start, end, &result);
    s.call(SCI_SETSEL, start, end);
    s.get(SCI_ENDUNDOACTION);
}
#[no_mangle]
extern "C" fn ed_sort_chars(s: Sci, locale: Locale) {
    if s.get(SCI_GETSELECTIONEMPTY) != 0 {
        return;
    }
    s.get(SCI_BEGINUNDOACTION);
    for i in 0..s.get(SCI_GETSELECTIONS) {
        let a = s.at(SCI_GETSELECTIONNSTART, i);
        let b = s.at(SCI_GETSELECTIONNEND, i);
        if a == b {
            continue;
        }
        let reversed = s.at(SCI_GETSELECTIONNCARET, i) == a;
        let source = s.bytes(a, b);
        let mut parts: Vec<Vec<u8>> = Vec::new();
        (locale.segments)(
            source.as_slice().into(),
            (&mut parts as *mut Vec<Vec<u8>>).cast(),
            collect_segment,
        );
        let newline = |p: &[u8]| matches!(p.first(), Some(b'\r' | b'\n'));
        let mut letters: Vec<_> = parts.iter().filter(|p| !newline(p)).collect();
        letters.sort_by(|a, b| locale.order(a, b));
        let mut sorted = letters.into_iter();
        let mut result = Vec::with_capacity(source.len());
        for p in &parts {
            result.extend_from_slice(if newline(p) {
                p
            } else {
                sorted.next().expect("one entry per grapheme")
            });
        }
        if result != source {
            s.replace(a, b, &result);
            s.call(SCI_SETSELECTIONNANCHOR, i, if reversed { b } else { a });
            s.call(SCI_SETSELECTIONNCARET, i, if reversed { a } else { b });
        }
    }
    s.get(SCI_ENDUNDOACTION);
}
#[no_mangle]
extern "C" fn ed_case(s: Sci, locale: Locale, mode: i32) {
    let caret = s.get(SCI_GETCURRENTPOS);
    let mut a = s.get(SCI_GETSELECTIONSTART);
    let mut b = s.get(SCI_GETSELECTIONEND);
    let selected = s.get(SCI_GETSELECTIONEMPTY) == 0;
    if !selected {
        a = s.call(SCI_WORDSTARTPOSITION, caret, 1);
        b = s.call(SCI_WORDENDPOSITION, caret, 1);
        if a == b {
            return;
        }
        s.call(SCI_SETSEL, a, b);
    }
    let at_end = caret == b;
    let offset = s.call(SCI_COUNTCHARACTERS, a, caret);
    let count = s.get(SCI_GETSELECTIONS);
    let mut ranges = Vec::new();
    for i in 0..count {
        let anchor = s.at(SCI_GETSELECTIONNANCHOR, i);
        let cursor = s.at(SCI_GETSELECTIONNCARET, i);
        if anchor != cursor {
            ranges.push((anchor.min(cursor), anchor.max(cursor), i, cursor < anchor));
        }
    }
    ranges.sort_by_key(|r| std::cmp::Reverse(r.0));
    s.get(SCI_BEGINUNDOACTION);
    for (start, end, i, reverse) in ranges {
        let before = s.bytes(start, end);
        if count == 1 && mode >= 2 && before.is_ascii() {
            s.get(if mode == 2 {
                SCI_UPPERCASE
            } else {
                SCI_LOWERCASE
            });
            b = s.get(SCI_GETSELECTIONEND);
            continue;
        }
        let mut after = Vec::new();
        // Use Qt's existing Unicode mapping for compatibility with older documents.
        match mode {
            0 | 1 => (locale.capitalize)(
                before.as_slice().into(),
                mode == 1,
                (&mut after as *mut Vec<u8>).cast(),
                collect_text,
            ),
            2 => after = String::from_utf8_lossy(&before).to_uppercase().into_bytes(),
            _ => after = String::from_utf8_lossy(&before).to_lowercase().into_bytes(),
        }
        if before == after {
            continue;
        }
        s.replace(start, end, &after);
        b = start + after.len() as isize;
        s.call(SCI_SETSELECTIONNANCHOR, i, if reverse { b } else { start });
        s.call(SCI_SETSELECTIONNCARET, i, if reverse { start } else { b });
    }
    s.get(SCI_ENDUNDOACTION);
    if !selected {
        let pos = if at_end {
            b
        } else {
            s.call(SCI_POSITIONRELATIVE, a, offset).min(b)
        };
        s.at(SCI_GOTOPOS, pos);
    }
}
