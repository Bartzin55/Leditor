// SPDX-License-Identifier: GPL-3.0-or-later
use super::*;
#[repr(C)]
#[derive(Clone, Copy, Debug)]
struct Hit {
    start: isize,
    end: isize,
}
fn matches(s: Sci, needle: Bytes, match_case: bool) -> Vec<Hit> {
    let mut hits = Vec::new();
    if needle.len > 0 {
        let length = s.get(SCI_GETLENGTH);
        s.at(
            SCI_SETSEARCHFLAGS,
            if match_case {
                SCFIND_MATCHCASE as isize
            } else {
                0
            },
        );
        let mut pos = 0;
        while pos < length {
            s.at(SCI_SETTARGETSTART, pos);
            s.at(SCI_SETTARGETEND, length);
            let start = s.call(
                SCI_SEARCHINTARGET,
                needle.len as isize,
                needle.data as isize,
            );
            if start < 0 {
                break;
            }
            pos = s.get(SCI_GETTARGETEND);
            if pos <= start {
                break;
            }
            hits.push(Hit { start, end: pos });
        }
    }
    hits
}
fn nearest(hits: &[Hit], top: isize, bottom: isize, caret: isize) -> i32 {
    if hits.is_empty() {
        return -1;
    }
    let (mut first, mut end) = (
        hits.partition_point(|h| h.end <= top),
        hits.partition_point(|h| h.start <= bottom),
    );
    if first >= end {
        (first, end) = (0, hits.len());
    }
    let anchor = caret.clamp(top, bottom.max(top));
    let index = first + hits[first..end].partition_point(|h| h.end <= anchor);
    let previous = index == end
        || (index > first
            && anchor < hits[index].start
            && anchor - hits[index - 1].end < hits[index].start - anchor);
    (index - usize::from(previous)) as i32
}

#[repr(C)]
#[derive(Default, Clone, Copy)]
struct Results {
    current: i32,
    total: i32,
    replaced: i32,
    status: i32,
}
#[derive(Default)]
struct Search {
    hits: Vec<Hit>,
    current: Option<usize>,
    replaced: i32,
    status: i32,
}
#[repr(C)]
#[derive(Clone, Copy)]
struct Bounds {
    left: i32,
    right: i32,
    bottom: i32,
}

const YELLOW: isize = 8;
const GREEN: isize = 9;
const INK: isize = 10;
fn paint(s: Sci, indicator: isize, range: Hit, fill: bool) {
    s.at(SCI_SETINDICATORCURRENT, indicator);
    s.call(
        if fill {
            SCI_INDICATORFILLRANGE
        } else {
            SCI_INDICATORCLEARRANGE
        },
        range.start,
        range.end - range.start,
    );
}
impl Search {
    fn clear(&mut self, s: Sci) {
        if !self.hits.is_empty() {
            let document = Hit {
                start: 0,
                end: s.get(SCI_GETLENGTH),
            };
            for indicator in [YELLOW, GREEN, INK] {
                paint(s, indicator, document, false);
            }
        }
        self.current = None;
        self.status = 0;
        self.replaced = 0;
        self.hits.clear();
    }
    fn choose(&mut self, s: Sci, index: usize, go: bool) {
        if let Some(old) = self.current {
            paint(s, GREEN, self.hits[old], false);
            paint(s, YELLOW, self.hits[old], true);
        }
        self.current = Some(index);
        let hit = self.hits[index];
        paint(s, YELLOW, hit, false);
        paint(s, GREEN, hit, true);
        if go {
            s.goto(hit.start);
        }
        self.status = 0;
    }
    fn scan(&mut self, s: Sci, query: Bytes, match_case: bool, view: Bounds, go: bool) {
        self.clear(s);
        self.hits = matches(s, query, match_case);
        if self.hits.is_empty() {
            return;
        }
        for &hit in &self.hits {
            paint(s, YELLOW, hit, true);
            paint(s, INK, hit, true);
        }
        let top = s.call(SCI_POSITIONFROMPOINT, view.left as isize, 0).max(0);
        let mut bottom = s.call(
            SCI_POSITIONFROMPOINT,
            view.right as isize,
            view.bottom as isize,
        );
        if bottom < top {
            bottom = s.get(SCI_GETLENGTH);
        }
        let index = nearest(&self.hits, top, bottom, s.get(SCI_GETCURRENTPOS));
        self.choose(s, index as usize, go);
    }
}
#[no_mangle]
extern "C" fn ed_search_new() -> *mut Search {
    Box::into_raw(Box::default())
}
#[no_mangle]
unsafe extern "C" fn ed_search_free(ptr: *mut Search) {
    drop(Box::from_raw(ptr));
}
#[no_mangle]
extern "C" fn ed_search_clear(model: &mut Search, s: Sci) {
    model.clear(s);
}
#[no_mangle]
extern "C" fn ed_search_scan(
    model: &mut Search,
    s: Sci,
    query: Bytes,
    case: bool,
    view: Bounds,
    go: bool,
) {
    model.scan(s, query, case, view, go);
}
#[no_mangle]
extern "C" fn ed_search_results(model: &Search) -> Results {
    Results {
        current: model.current.map_or(0, |i| i as i32 + 1),
        total: model.hits.len() as i32,
        replaced: model.replaced,
        status: model.status,
    }
}
#[no_mangle]
extern "C" fn ed_search_moved(model: &mut Search, s: Sci) -> bool {
    let pos = s.get(SCI_GETCURRENTPOS);
    let next = model.hits.partition_point(|h| h.start <= pos);
    if next == 0 || pos >= model.hits[next - 1].end || model.current == Some(next - 1) {
        return false;
    }
    model.choose(s, next - 1, false);
    true
}
#[no_mangle]
extern "C" fn ed_search_next(model: &mut Search, s: Sci, step: i32) {
    if let Some(i) = model.current {
        let next = (i as i64 + i64::from(step)).rem_euclid(model.hits.len() as i64);
        model.choose(s, next as usize, true);
    }
}
#[no_mangle]
unsafe extern "C" fn ed_search_replace(
    model: &mut Search,
    s: Sci,
    query: Bytes,
    case: bool,
    view: Bounds,
    value: Bytes,
    all: bool,
) {
    let Some(current) = model.current else {
        return;
    };
    if s.get(SCI_GETREADONLY) != 0 {
        return;
    }
    let chosen = if all {
        &model.hits[..]
    } else {
        &model.hits[current..=current]
    };
    let bytes = value.as_slice();
    let mut length = s.get(SCI_GETLENGTH) as i64;
    for hit in chosen {
        length += bytes.len() as i64 - (hit.end - hit.start) as i64;
    }
    if length >= i32::MAX.into() {
        model.status = 3;
        return;
    }
    let count = chosen.len() as i32;
    let resume = chosen[0].start + bytes.len() as isize;
    s.get(SCI_BEGINUNDOACTION);
    for h in chosen.iter().rev() {
        s.replace(h.start, h.end, bytes);
    }
    s.get(SCI_ENDUNDOACTION);
    model.scan(s, query, case, view, false);
    if !all && !model.hits.is_empty() {
        let next = model.hits.partition_point(|h| h.start < resume) % model.hits.len();
        model.choose(s, next, true);
    }
    model.status = if all { 2 } else { 1 };
    model.replaced = count;
}
