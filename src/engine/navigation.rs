// SPDX-License-Identifier: GPL-3.0-or-later
use super::*;
fn parse_line(bytes: &[u8], count: i32) -> Option<i32> {
    let text = std::str::from_utf8(bytes).ok()?.trim();
    if text.is_empty() || !text.bytes().all(|c| c.is_ascii_digit()) {
        return None;
    }
    text.parse::<i32>()
        .ok()
        .filter(|n| (1..=count).contains(n))
        .map(|n| n - 1)
}
#[no_mangle]
unsafe extern "C" fn ed_line(text: Bytes, count: i32) -> i32 {
    parse_line(text.as_slice(), count).unwrap_or(-1)
}
#[no_mangle]
extern "C" fn ed_jump(s: Sci, line: i32) {
    if (0..s.get(SCI_GETLINECOUNT)).contains(&(line as isize)) {
        s.at(SCI_ENSUREVISIBLE, line as isize);
        s.at(SCI_GOTOLINE, line as isize);
        s.get(SCI_SCROLLCARET);
    }
}
// Short documents use 3 pixels per line. Long documents sample across the
// entire file, including the last line, with work bounded by the widget size.
fn map_height(lines: isize, height: i32) -> i32 {
    (lines as i64 * 3).clamp(1, height.max(1) as i64) as i32
}
fn line_at(y: i32, height: i32, lines: isize) -> isize {
    let h = map_height(lines, height);
    if lines <= 1 {
        return 0;
    }
    if h <= 1 {
        return 0;
    }
    if lines as i64 * 3 <= height as i64 {
        return (y.clamp(0, h - 1) / 3) as isize;
    }
    (i64::from(y.clamp(0, h - 1)) * (lines - 1) as i64 / i64::from(h - 1)) as isize
}
#[no_mangle]
extern "C" fn ed_map_y(line: i32, lines: i32, height: i32) -> i32 {
    if line >= lines {
        return map_height(lines as isize, height);
    }
    if i64::from(lines) * 3 <= height.into() {
        return line.max(0) * 3;
    }
    (i64::from(line.max(0)) * i64::from(height - 1) / i64::from((lines - 1).max(1))) as i32
}
#[no_mangle]
unsafe extern "C" fn ed_map_draw(s: Sci, out: *mut u8, width: i32, height: i32) {
    if width <= 0 || height <= 0 {
        return;
    }
    let w = width as usize;
    let pixels = std::slice::from_raw_parts_mut(out, w * height as usize);
    pixels.fill(0);
    let lines = s.get(SCI_GETLINECOUNT);
    let tab = s.get(SCI_GETTABWIDTH).max(1) as usize;
    // SCI_GETSTYLEDTEXT returns (byte, style) pairs and two trailing zeros.
    // Read each sampled row once, regardless of how many styles it contains.
    let mut sample = vec![0; w * 4];
    let mut styled = vec![0; 2 * (sample.len() + 1)];
    let mut previous = -1;
    for y in 0..map_height(lines, height) {
        let line = line_at(y, height, lines);
        if line == previous {
            continue;
        }
        previous = line;
        let start = s.at(SCI_POSITIONFROMLINE, line);
        let end = s
            .at(SCI_GETLINEENDPOSITION, line)
            .min(start + sample.len() as isize);
        (s.read)(s.widget, start, end, styled.as_mut_ptr(), true);
        let bytes = &mut sample[..(end - start) as usize];
        for (i, byte) in bytes.iter_mut().enumerate() {
            *byte = styled[i * 2];
        }
        // The bounded sample may end inside a UTF-8 scalar.
        let text = match std::str::from_utf8(bytes) {
            Ok(text) => text,
            Err(err) => std::str::from_utf8(&bytes[..err.valid_up_to()]).unwrap_or(""),
        };
        let row = &mut pixels[y as usize * w..][..w];
        let mut column = 0;
        for (offset, ch) in text.char_indices() {
            if column >= w {
                break;
            }
            if !ch.is_whitespace() {
                // Index zero is the background. Style 255 belongs to the margin.
                row[column] = styled[2 * offset + 1].saturating_add(1);
            }
            column += if ch == '\t' { tab - column % tab } else { 1 };
        }
    }
}
#[no_mangle]
extern "C" fn ed_map_click(s: Sci, x: i32, y: i32, _width: i32, height: i32) {
    let line = line_at(y, height, s.get(SCI_GETLINECOUNT));
    s.at(SCI_ENSUREVISIBLE, line);
    s.goto(s.call(SCI_FINDCOLUMN, line, x.max(0) as isize));
}
#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn jump_uses_one_based_logical_lines() {
        assert_eq!(parse_line(b" 3 ", 3), Some(2));
        for bad in [b"0".as_slice(), b"4", b"-1", b"+1", b"99999999999", b""] {
            assert_eq!(parse_line(bad, 3), None);
        }
    }
    #[test]
    fn map_reaches_both_ends_and_clamps_empty_space() {
        assert_eq!(line_at(499, 500, 10), 9);
        assert_eq!(line_at(0, 500, 100_000), 0);
        assert_eq!(line_at(499, 500, 100_000), 99_999);
        assert_eq!(ed_map_y(50, 100, 500), 150);
    }
}
