// SPDX-License-Identifier: GPL-3.0-or-later
use super::*;
use std::collections::BTreeMap;
#[repr(C)]
#[derive(Default, Clone, Copy)]
struct Counts {
    lines: i32,
    columns: i64,
    characters: i64,
}
impl Counts {
    fn include(&mut self, other: Self) {
        self.lines += other.lines;
        self.columns = self.columns.max(other.columns);
        self.characters += other.characters;
    }
}
#[derive(Default)]
struct Cache {
    rows: Vec<Counts>,
    widths: BTreeMap<i64, usize>,
    total: i64,
    valid: bool,
}
impl Cache {
    fn measure(&mut self, s: Sci, line: usize, count: usize) {
        let i = line as isize;
        let start = s.at(SCI_POSITIONFROMLINE, i);
        let end = s.at(SCI_GETLINEENDPOSITION, i);
        let next = if line + 1 < count {
            s.at(SCI_POSITIONFROMLINE, i + 1)
        } else {
            end
        };
        let row = Counts {
            lines: 1,
            columns: s.at(SCI_GETCOLUMN, end) as i64,
            characters: (s.call(SCI_COUNTCHARACTERS, start, end) + next - end) as i64,
        };
        self.rows[line] = row;
        *self.widths.entry(row.columns).or_default() += 1;
        self.total += row.characters;
    }
    fn ensure(&mut self, s: Sci) {
        if self.valid {
            return;
        }
        let count = s.get(SCI_GETLINECOUNT) as usize;
        self.rows.resize(count, Counts::default());
        self.widths.clear();
        self.total = 0;
        for line in 0..count {
            self.measure(s, line, count);
        }
        self.valid = true;
    }
    fn changed(&mut self, s: Sci, pos: i32, delta: i32) {
        if !self.valid {
            return;
        }
        let old = self.rows.len() as isize;
        let count = s.get(SCI_GETLINECOUNT);
        let delta = delta as isize;
        if count - old != delta {
            self.valid = false;
            return;
        }
        // Include the neighbours when an edit splits or joins CRLF.
        let line = s.at(SCI_LINEFROMPOSITION, pos as isize);
        let first = (line - 1).max(0) as usize;
        let end = (line + 2 + (-delta).max(0)).min(old) as usize;
        for row in &self.rows[first..end] {
            let freq = self.widths.get_mut(&row.columns).expect("cached width");
            *freq -= 1;
            if *freq == 0 {
                self.widths.remove(&row.columns);
            }
            self.total -= row.characters;
        }
        let changed = (end as isize + delta) as usize;
        self.rows.splice(
            first..end,
            std::iter::repeat(Counts::default()).take(changed - first),
        );
        for i in first..changed {
            self.measure(s, i, count as usize);
        }
    }
    fn totals(&self) -> Counts {
        Counts {
            lines: self.rows.len() as i32,
            columns: self.widths.keys().next_back().copied().unwrap_or(0),
            characters: self.total,
        }
    }
    fn range(&self, s: Sci, a: isize, b: isize) -> Counts {
        let mut result = Counts::default();
        if a >= b {
            return result;
        }
        let first = s.at(SCI_LINEFROMPOSITION, a);
        let last = s.at(SCI_LINEFROMPOSITION, b - 1);
        if a == 0 && b == s.get(SCI_GETLENGTH) {
            return Counts {
                lines: last as i32 + 1,
                ..self.totals()
            };
        }
        for line in first..=last {
            if line > first && line < last {
                result.include(self.rows[line as usize]);
                continue;
            }
            let end = s.at(SCI_GETLINEENDPOSITION, line);
            let from = a.max(s.at(SCI_POSITIONFROMLINE, line));
            let to = if line < last {
                s.at(SCI_POSITIONFROMLINE, line + 1)
            } else {
                b
            };
            let (x, y) = (from.min(end), to.min(end));
            result.include(Counts {
                lines: 1,
                columns: (s.at(SCI_GETCOLUMN, y) - s.at(SCI_GETCOLUMN, x)) as i64,
                characters: (s.call(SCI_COUNTCHARACTERS, x, y) + (to - from) - (y - x)) as i64,
            });
        }
        result
    }
}
#[no_mangle]
extern "C" fn ed_stats_new() -> *mut Cache {
    Box::into_raw(Box::default())
}
#[no_mangle]
unsafe extern "C" fn ed_stats_free(ptr: *mut Cache) {
    drop(Box::from_raw(ptr));
}
#[no_mangle]
extern "C" fn ed_stats_invalidate(c: &mut Cache) {
    c.valid = false;
}
#[no_mangle]
extern "C" fn ed_stats_changed(c: &mut Cache, s: Sci, pos: i32, delta: i32) {
    c.changed(s, pos, delta);
}
#[no_mangle]
extern "C" fn ed_stats(c: &mut Cache, s: Sci, selection: bool) -> Counts {
    c.ensure(s);
    if !selection {
        return c.totals();
    }
    let mut result = Counts::default();
    for i in 0..s.get(SCI_GETSELECTIONS) {
        result.include(c.range(
            s,
            s.at(SCI_GETSELECTIONNSTART, i),
            s.at(SCI_GETSELECTIONNEND, i),
        ));
    }
    result
}
