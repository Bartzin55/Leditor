// SPDX-License-Identifier: GPL-3.0-or-later
use super::*;

#[no_mangle]
extern "C" fn ed_outdent(s: Sci) {
    let a = s.get(SCI_GETSELECTIONSTART);
    let b = s.get(SCI_GETSELECTIONEND);
    let first = s.at(SCI_LINEFROMPOSITION, a);
    let mut last = s.at(SCI_LINEFROMPOSITION, b);
    if last > first && b == s.at(SCI_POSITIONFROMLINE, last) {
        last -= 1;
    }
    let width = s.get(SCI_GETINDENT);
    s.get(SCI_BEGINUNDOACTION);
    for line in first..=last {
        let begin = s.at(SCI_POSITIONFROMLINE, line);
        let end = s
            .at(SCI_GETLINEINDENTPOSITION, line)
            .min(s.call(SCI_FINDCOLUMN, line, width));
        if end > begin {
            s.call(SCI_DELETERANGE, begin, end - begin);
        }
    }
    s.get(SCI_ENDUNDOACTION);
}
#[no_mangle]
extern "C" fn ed_tab(s: Sci) {
    let a = s.get(SCI_GETSELECTIONSTART);
    let b = s.get(SCI_GETSELECTIONEND);
    if s.at(SCI_LINEFROMPOSITION, a) != s.at(SCI_LINEFROMPOSITION, b) {
        s.get(SCI_TAB);
    } else {
        let mut unit = if s.get(SCI_GETUSETABS) != 0 {
            vec![b'\t']
        } else {
            vec![b' '; s.get(SCI_GETINDENT).clamp(1, 8) as usize]
        };
        unit.push(0);
        s.call(SCI_REPLACESEL, 0, unit.as_ptr() as isize);
    }
}
#[no_mangle]
extern "C" fn ed_above(s: Sci) {
    let line = s.at(SCI_LINEFROMPOSITION, s.get(SCI_GETCURRENTPOS));
    let start = s.at(SCI_POSITIONFROMLINE, line);
    s.get(SCI_BEGINUNDOACTION);
    s.at(SCI_GOTOPOS, start);
    s.get(SCI_NEWLINE);
    s.at(SCI_GOTOPOS, start);
    s.get(SCI_ENDUNDOACTION);
}
#[no_mangle]
extern "C" fn ed_trim(s: Sci, keep_typing: bool) -> i32 {
    let caret = s.get(SCI_GETCURRENTPOS);
    let current = s.at(SCI_LINEFROMPOSITION, caret);
    let mut deferred = -1;
    s.get(SCI_BEGINUNDOACTION);
    for line in (0..s.get(SCI_GETLINECOUNT)).rev() {
        let end = s.at(SCI_GETLINEENDPOSITION, line);
        let mut start = end;
        while start > 0 && matches!(s.at(SCI_GETCHARAT, start - 1), 9 | 32) {
            start -= 1;
        }
        if start == end {
            continue;
        }
        if keep_typing && line == current && caret >= start {
            deferred = line as i32;
        } else {
            s.call(SCI_DELETERANGE, start, end - start);
        }
    }
    s.get(SCI_ENDUNDOACTION);
    deferred
}
#[no_mangle]
extern "C" fn ed_pair(s: Sci, key: u32) -> bool {
    if s.get(SCI_GETSELECTIONS) != 1 || s.get(SCI_GETREADONLY) != 0 {
        return false;
    }
    let Ok(ch) = u8::try_from(key) else {
        return false;
    };
    let close = match ch {
        b'(' => b')',
        b'[' => b']',
        b'{' => b'}',
        b'\'' | b'"' => ch,
        b')' | b']' | b'}' => 0,
        _ => return false,
    };
    let a = s.get(SCI_GETSELECTIONSTART);
    let b = s.get(SCI_GETSELECTIONEND);
    let quote = matches!(ch, b'\'' | b'"');
    if quote && a == b {
        let mut pos = a;
        while pos > 0 && s.at(SCI_GETCHARAT, pos - 1) == 92 {
            pos -= 1;
        }
        if (a - pos) % 2 != 0 {
            return false;
        }
    }
    if a == b && (close == 0 || quote) && s.at(SCI_GETCHARAT, b) == ch as isize {
        s.at(SCI_GOTOPOS, b + 1);
        return true;
    }
    if close == 0 || (quote && a == b && s.call(SCI_WORDSTARTPOSITION, a, 1) < a) {
        return false;
    }
    let reverse = s.get(SCI_GETCURRENTPOS) == a;
    s.get(SCI_BEGINUNDOACTION);
    s.call(SCI_INSERTTEXT, b, [close, 0].as_ptr() as isize);
    s.call(SCI_INSERTTEXT, a, [ch, 0].as_ptr() as isize);
    let (anchor, caret) = if reverse { (b, a) } else { (a, b) };
    s.call(SCI_SETSEL, anchor + 1, caret + 1);
    s.get(SCI_ENDUNDOACTION);
    true
}

#[no_mangle]
extern "C" fn ed_keep_draft(s: Sci, named: bool, unsupported: bool) -> bool {
    !unsupported && (!named || s.get(SCI_GETMODIFY) != 0)
}
#[no_mangle]
extern "C" fn ed_load(s: Sci, bytes: Bytes, eol: i32) {
    s.at(SCI_SETUNDOCOLLECTION, 0);
    s.get(SCI_CLEARALL);
    if bytes.len != 0 {
        s.call(SCI_ADDTEXT, bytes.len as isize, bytes.data as isize);
    }
    s.at(SCI_SETUNDOCOLLECTION, 1);
    s.get(SCI_EMPTYUNDOBUFFER);
    s.at(SCI_SETEOLMODE, eol as isize);
    s.at(SCI_GOTOPOS, 0);
    s.at(SCI_SETXOFFSET, 0);
    s.get(SCI_SETSAVEPOINT);
}
