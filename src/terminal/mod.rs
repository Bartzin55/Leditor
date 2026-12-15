// SPDX-License-Identifier: GPL-3.0-or-later
//! One Alacritty PTY and independent scrollback per tab. Only the GUI thread
//! owns the opaque Terminal pointer. The PTY thread never calls into Qt.
mod process;
mod render;

use crate::engine::Bytes;
use alacritty_terminal::{
    event::{Event, EventListener, WindowSize},
    event_loop::{EventLoop, EventLoopSender, Msg, State},
    grid::{Dimensions, Scroll},
    index::{Column, Line, Point, Side},
    selection::{Selection, SelectionType},
    sync::FairMutex,
    term::TermMode,
    tty, Term,
};
use std::{
    io,
    path::{Path, PathBuf},
    sync::{
        atomic::{AtomicBool, Ordering},
        mpsc, Arc,
    },
    thread::JoinHandle,
};

#[derive(Clone)]
struct Listener {
    dirty: Arc<AtomicBool>,
    requests: mpsc::Sender<Event>,
}

impl EventListener for Listener {
    fn send_event(&self, event: Event) {
        match event {
            Event::Wakeup => self.dirty.store(true, Ordering::Release),
            Event::PtyWrite(_) | Event::TextAreaSizeRequest(_) | Event::ColorRequest(..) => {
                let _ = self.requests.send(event);
            }
            // Clipboard access is restricted to explicit user shortcuts.
            _ => (),
        }
    }
}

#[derive(Clone, Copy, PartialEq)]
#[repr(C)]
struct Size {
    cols: u16,
    rows: u16,
    width: u16,
    height: u16,
}

impl Dimensions for Size {
    fn columns(&self) -> usize {
        self.cols.into()
    }
    fn screen_lines(&self) -> usize {
        self.rows.into()
    }
    fn total_lines(&self) -> usize {
        self.rows.into()
    }
}
impl From<Size> for WindowSize {
    fn from(s: Size) -> Self {
        Self {
            num_cols: s.cols,
            num_lines: s.rows,
            cell_width: s.width,
            cell_height: s.height,
        }
    }
}

struct Terminal {
    grid: Arc<FairMutex<Term<Listener>>>,
    sender: EventLoopSender,
    worker: JoinHandle<(EventLoop<tty::Pty, Listener>, State)>,
    requests: mpsc::Receiver<Event>,
    dirty: Arc<AtomicBool>,
    size: Size,
    pid: u32,
    program: PathBuf,
    dark: bool,
}

impl Terminal {
    fn open(directory: &Path, size: Size) -> io::Result<Self> {
        let shell = process::shell();
        #[cfg(windows)]
        if shell.is_none() {
            return Err(io::Error::from(io::ErrorKind::NotFound));
        }
        let mut options = tty::Options {
            working_directory: Some(directory.to_owned()),
            ..Default::default()
        };
        if let Some(path) = &shell {
            #[cfg(windows)]
            let program = format!("\"{}\"", path.display());
            #[cfg(unix)]
            let program = path.to_string_lossy().into_owned();
            options.shell = Some(tty::Shell::new(program, vec![]));
        }
        options.env.insert("TERM".into(), "xterm-256color".into());
        options.env.insert("COLORTERM".into(), "truecolor".into());
        Self::spawn(options, size, shell)
    }

    fn spawn(options: tty::Options, size: Size, shell: Option<PathBuf>) -> io::Result<Self> {
        let pty = tty::new(&options, size.into(), 0)?;
        let pid = process::pid(&pty);
        #[cfg(unix)]
        let shell = process::executable(pid).or(shell);
        let program = shell.unwrap_or_else(|| "shell".into());
        let (tx, requests) = mpsc::channel();
        let dirty = Arc::new(AtomicBool::new(true));
        let proxy = Listener {
            dirty: dirty.clone(),
            requests: tx,
        };
        let grid = Arc::new(FairMutex::new(Term::new(
            Default::default(),
            &size,
            proxy.clone(),
        )));
        let events = EventLoop::new(grid.clone(), proxy, pty, true, false)?;
        let sender = events.channel();
        let worker = events.spawn();
        Ok(Self {
            grid,
            sender,
            worker,
            requests,
            dirty,
            size,
            pid,
            program,
            dark: true,
        })
    }

    fn write(&self, bytes: Vec<u8>) {
        let _ = self.sender.send(Msg::Input(bytes.into()));
    }

    fn poll(&self) -> i32 {
        if self.worker.is_finished() {
            return -1;
        }
        for event in self.requests.try_iter().take(128) {
            let response = match event {
                Event::PtyWrite(s) => s,
                Event::TextAreaSizeRequest(reply) => reply(self.size.into()),
                Event::ColorRequest(i, reply) => reply(render::rgb(i, self.dark)),
                _ => continue,
            };
            self.write(response.into_bytes());
        }
        self.dirty.swap(false, Ordering::AcqRel) as i32
    }
}

impl Drop for Terminal {
    fn drop(&mut self) {
        // Alacritty owns the process and PTY. Its I/O thread closes the
        // pseudoconsole / hangs up and reaps the shell on shutdown.
        let _ = self.sender.send(Msg::Shutdown);
    }
}

// Returns an owned shell label or a diagnostic in 'message' (ed_bytes_free).
#[no_mangle]
unsafe extern "C" fn ed_term_open(cwd: Bytes, size: Size, message: &mut Bytes) -> *mut Terminal {
    // Some ConPTY initialization failures are assertions inside the
    // backend. Keep a failed launch from unwinding across the Qt ABI.
    let directory = Path::new(cwd.text());
    let opened = std::panic::catch_unwind(|| Terminal::open(directory, size))
        .unwrap_or_else(|_| Err(io::Error::other("PTY initialization failed")));
    match opened {
        Ok(t) => {
            *message = Bytes::owned(
                t.program
                    .file_stem()
                    .unwrap_or_default()
                    .to_string_lossy()
                    .into_owned(),
            );
            Box::into_raw(Box::new(t))
        }
        Err(e) => {
            *message = Bytes::owned(e.to_string());
            std::ptr::null_mut()
        }
    }
}

#[no_mangle]
unsafe extern "C" fn ed_term_free(ptr: *mut Terminal) {
    if !ptr.is_null() {
        drop(Box::from_raw(ptr));
    }
}

#[no_mangle]
extern "C" fn ed_term_poll(t: &Terminal) -> i32 {
    t.poll()
}

#[no_mangle]
extern "C" fn ed_term_busy(t: &Terminal) -> bool {
    !t.worker.is_finished()
        && (process::busy(t.pid, &t.program) || t.grid.lock().mode().contains(TermMode::ALT_SCREEN))
}

#[no_mangle]
extern "C" fn ed_term_resize(t: &mut Terminal, size: Size) {
    if size == t.size {
        return;
    }
    t.size = size;
    t.grid.lock().resize(size);
    let _ = t.sender.send(Msg::Resize(size.into()));
}

fn input(data: &[u8], paste: bool, mode: TermMode) -> Vec<u8> {
    if paste {
        let clean = String::from_utf8_lossy(data).replace(['\x1b', '\0'], "");
        if mode.contains(TermMode::BRACKETED_PASTE) {
            return format!("\x1b[200~{clean}\x1b[201~").into_bytes();
        }
        return clean.replace("\r\n", "\r").replace('\n', "\r").into_bytes();
    }
    let mut bytes = data.to_vec();
    if mode.contains(TermMode::APP_CURSOR) && matches!(data, [27, b'[', b'A'..=b'D' | b'H' | b'F'])
    {
        bytes[1] = b'O';
    }
    bytes
}

#[no_mangle]
unsafe extern "C" fn ed_term_input(t: &Terminal, data: Bytes, paste: bool) {
    let mut term = t.grid.lock();
    term.selection = None;
    term.scroll_display(Scroll::Bottom);
    let mode = *term.mode();
    drop(term);
    t.write(input(data.as_slice(), paste, mode));
}

#[no_mangle]
extern "C" fn ed_term_scroll(t: &Terminal, delta: i32) {
    t.grid.lock().scroll_display(Scroll::Delta(delta));
}

#[no_mangle]
extern "C" fn ed_term_select(t: &Terminal, col: usize, row: usize, right: bool, start: bool) {
    let mut term = t.grid.lock();
    let line = row.min(term.screen_lines() - 1) as i32 - term.grid().display_offset() as i32;
    let point = Point::new(Line(line), Column(col.min(term.columns() - 1)));
    let side = if right { Side::Right } else { Side::Left };
    if start {
        term.selection = Some(Selection::new(SelectionType::Simple, point, side));
    } else if let Some(selection) = term.selection.as_mut() {
        selection.update(point, side);
    }
}

#[no_mangle]
extern "C" fn ed_term_copy(t: &Terminal) -> Bytes {
    Bytes::owned(t.grid.lock().selection_to_string().unwrap_or_default())
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn paste_respects_terminal_mode_and_filters_escape_injection() {
        assert_eq!(input(b"a\r\nb\n", true, TermMode::empty()), b"a\rb\r");
        assert_eq!(
            input(b"a\x1b[201~b", true, TermMode::BRACKETED_PASTE),
            b"\x1b[200~a[201~b\x1b[201~"
        );
    }

    #[test]
    fn arrows_follow_application_cursor_mode() {
        assert_eq!(input(b"\x1b[A", false, TermMode::APP_CURSOR), b"\x1bOA");
        assert_eq!(input(b"\x1b[A", false, TermMode::empty()), b"\x1b[A");
        assert_eq!(input(b"\x03", false, TermMode::APP_CURSOR), b"\x03");
    }

    #[cfg(target_os = "linux")]
    #[test]
    fn interactive_pty_reports_jobs_resizes_and_keeps_history() {
        use std::time::{Duration, Instant};
        let wait = |check: &dyn Fn() -> bool| {
            let start = Instant::now();
            while !check() {
                assert!(start.elapsed() < Duration::from_secs(5));
                std::thread::sleep(Duration::from_millis(10));
            }
        };
        let size = Size {
            cols: 80,
            rows: 12,
            width: 8,
            height: 16,
        };
        // Do not read the developer's shell startup scripts in the test.
        let options = tty::Options {
            working_directory: Some("/".into()),
            shell: Some(tty::Shell::new("/bin/sh".into(),vec!["-c".into(),
                r#"test -t 0 && printf '\033[32mready\033[0m\n'; sleep 0.5; read line; stty size; pwd; read line"#.into()])),
            ..Default::default()
        };
        let mut tab = Terminal::spawn(options, size, None).unwrap();
        wait(&|| ed_term_busy(&tab));
        ed_term_resize(
            &mut tab,
            Size {
                rows: 15,
                cols: 90,
                ..size
            },
        );
        tab.write(b"\r".to_vec());
        let contents = || {
            tab.grid
                .lock()
                .renderable_content()
                .display_iter
                .map(|i| i.c)
                .collect::<String>()
        };
        wait(&|| contents().contains("15 90") && contents().contains('/') && !ed_term_busy(&tab));
        ed_term_select(&tab, 0, 0, false, true);
        ed_term_select(&tab, 4, 0, true, false);
        assert_eq!(
            tab.grid.lock().selection_to_string().as_deref(),
            Some("ready")
        );
        tab.write(b"\r".to_vec());
        wait(&|| tab.poll() == -1);
    }
}
