// SPDX-License-Identifier: GPL-3.0-or-later
use super::*;

// The editor reserves indicator 11 for overflow, separate from Find's 8–10.
// A Scintilla column counts tab stops and UTF-8 characters, not bytes.
#[no_mangle]
extern "C" fn ed_ruler(s: Sci, column: i32, first: i32, last: i32) {
    let first = first.max(0) as isize;
    let last = (last as isize).min(s.get(SCI_GETLINECOUNT) - 1);
    if first > last {
        return;
    }
    let previous = s.get(SCI_GETINDICATORCURRENT);
    s.at(SCI_SETINDICATORCURRENT, 11);
    let start = s.at(SCI_POSITIONFROMLINE, first);
    let end = if last + 1 == s.get(SCI_GETLINECOUNT) {
        s.get(SCI_GETLENGTH)
    } else {
        s.at(SCI_POSITIONFROMLINE, last + 1)
    };
    s.call(SCI_INDICATORCLEARRANGE, start, end - start);
    if column > 0 {
        for line in first..=last {
            let end = s.at(SCI_GETLINEENDPOSITION, line);
            let overflow = s.call(SCI_FINDCOLUMN, line, column as isize);
            if overflow >= 0 && overflow < end {
                s.call(SCI_INDICATORFILLRANGE, overflow, end - overflow);
            }
        }
    }
    s.at(SCI_SETINDICATORCURRENT, previous);
}
