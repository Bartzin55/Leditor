mod render;
mod session;
#[cfg(windows)]
mod win_job;
use gtk::{gdk, glib, prelude::*};
use session::Session;
use std::{
    cell::{Cell, RefCell},
    path::Path,
    rc::Rc,
};

// ConPTY requests the initial cursor position. Shells and TUIs can make
// the same request later. Answer from the emulated screen, even when hidden.
pub(crate) struct Replies(std::sync::mpsc::Sender<Vec<u8>>);
impl vt100::Callbacks for Replies {
    fn unhandled_csi(
        &mut self,
        screen: &mut vt100::Screen,
        first: Option<u8>,
        second: Option<u8>,
        params: &[&[u16]],
        op: char,
    ) {
        if first.is_some() || second.is_some() {
            return;
        }
        let reply = match (op, params) {
            ('n', [[6]]) => {
                let (r, c) = screen.cursor_position();
                format!("\x1b[{};{}R", r + 1, c + 1)
            }
            ('n', [[5]]) => "\x1b[0n".into(),
            ('c', [] | [[0]]) => "\x1b[?1;2c".into(),
            _ => return,
        };
        let _ = self.0.send(reply.into_bytes());
    }
}

pub struct Terminal {
    pub view: gtk::DrawingArea,
    pub dot: gtk::Label,
    pub name: String,
    session: RefCell<Session>,
    pub(crate) parser: RefCell<vt100::Parser<Replies>>,
    light: Cell<bool>,
    im: gtk::IMMulticontext,
    cell: Cell<(i32, i32)>,
}

impl Terminal {
    pub fn new(cwd: &Path) -> Result<Rc<Self>, String> {
        let (session, name) = Session::start(cwd)?;
        let view = gtk::DrawingArea::builder()
            .focusable(true)
            .hexpand(true)
            .vexpand(true)
            .build();
        let im = gtk::IMMulticontext::new();
        im.set_client_widget(Some(&view));
        let dot = gtk::Label::new(Some("●"));
        dot.add_css_class("terminal-busy");
        dot.set_visible(false);
        let replies = Replies(session.input.clone());
        let term = Rc::new(Self {
            light: Cell::new(false),
            cell: Cell::new(render::metrics(&view)),
            view,
            session: RefCell::new(session),
            name,
            parser: RefCell::new(vt100::Parser::new_with_callbacks(24, 80, 4000, replies)),
            dot,
            im,
        });
        let weak = Rc::downgrade(&term);
        term.view.set_draw_func(move |area, cr, _, _| {
            if let Some(t) = weak.upgrade() {
                render::draw(
                    area,
                    cr,
                    t.parser.borrow().screen(),
                    t.cell.get(),
                    t.light.get(),
                );
            }
        });
        let weak = Rc::downgrade(&term);
        term.view.connect_resize(move |area, width, height| {
            let Some(t) = weak.upgrade() else { return };
            if width <= 0 || height <= 0 {
                return;
            }
            let cell = render::metrics(area);
            t.cell.set(cell);
            let rows = (height / cell.1.max(1)).clamp(1, 512) as u16;
            let cols = (width / cell.0.max(1)).clamp(2, 1024) as u16;
            if (rows, cols) != t.parser.borrow().screen().size() {
                let size = portable_pty::PtySize {
                    rows,
                    cols,
                    pixel_width: width.min(65535) as u16,
                    pixel_height: height.min(65535) as u16,
                };
                if t.session.borrow().master.resize(size).is_ok() {
                    t.parser.borrow_mut().screen_mut().set_size(rows, cols);
                }
            }
        });
        let click = gtk::GestureClick::new();
        let view = term.view.downgrade();
        click.connect_pressed(move |_, _, _, _| {
            if let Some(v) = view.upgrade() {
                v.grab_focus();
            }
        });
        term.view.add_controller(click);
        let scroll = gtk::EventControllerScroll::new(gtk::EventControllerScrollFlags::VERTICAL);
        let weak = Rc::downgrade(&term);
        scroll.connect_scroll(move |_, _, dy| {
            if let Some(t) = weak.upgrade() {
                let mut p = t.parser.borrow_mut();
                let pos = p.screen().scrollback();
                p.screen_mut()
                    .set_scrollback(pos.saturating_add_signed((-dy * 3.).round() as isize));
                t.view.queue_draw();
            }
            glib::Propagation::Stop
        });
        term.view.add_controller(scroll);
        let focus = gtk::EventControllerFocus::new();
        let im = term.im.clone();
        focus.connect_enter(move |_| im.focus_in());
        let im = term.im.clone();
        focus.connect_leave(move |_| im.focus_out());
        term.view.add_controller(focus);
        let weak = Rc::downgrade(&term);
        term.im.connect_commit(move |_, s| {
            if let Some(t) = weak.upgrade() {
                t.send(s.as_bytes())
            }
        });
        Ok(term)
    }
    pub fn set_light(&self, light: bool) {
        self.light.set(light);
        self.view.queue_draw();
    }
    pub fn busy(&self) -> bool {
        self.session.borrow().busy()
    }
    pub fn poll(&self) -> bool {
        let mut s = self.session.borrow_mut();
        let mut changed = false;
        for data in s.output.try_iter().take(16) {
            self.parser.borrow_mut().process(&data);
            changed = true;
        }
        if changed {
            self.view.queue_draw();
        }
        s.exited()
    }
    pub(crate) fn send(&self, bytes: &[u8]) {
        self.parser.borrow_mut().screen_mut().set_scrollback(0);
        let _ = self.session.borrow().input.send(bytes.to_owned());
        self.view.queue_draw();
    }
    pub fn key(
        &self,
        controller: &gtk::EventControllerKey,
        key: gdk::Key,
        state: gdk::ModifierType,
    ) {
        use gdk::{Key, ModifierType as M};
        let ctrl = state.contains(M::CONTROL_MASK);
        let alt = state.contains(M::ALT_MASK);
        if ctrl && state.contains(M::SHIFT_MASK) && key.to_lower() == Key::v {
            let input = self.session.borrow().input.clone();
            let bracketed = self.parser.borrow().screen().bracketed_paste();
            self.view
                .clipboard()
                .read_text_async(gtk::gio::Cancellable::NONE, move |result| {
                    if let Ok(Some(text)) = result {
                        let text = text
                            .replace('\x1b', "")
                            .replace("\r\n", "\n")
                            .replace('\n', "\r");
                        let text = if bracketed {
                            format!("\x1b[200~{text}\x1b[201~")
                        } else {
                            text
                        };
                        let _ = input.send(text.into_bytes());
                    }
                });
            return;
        }
        let app = self.parser.borrow().screen().application_cursor();
        let seq = match key {
            Key::Return | Key::KP_Enter => "\r",
            Key::Tab => "\t",
            Key::ISO_Left_Tab => "\x1b[Z",
            Key::BackSpace => "\x7f",
            Key::Delete => "\x1b[3~",
            Key::Escape => "\x1b",
            Key::Up => {
                if app {
                    "\x1bOA"
                } else {
                    "\x1b[A"
                }
            }
            Key::Down => {
                if app {
                    "\x1bOB"
                } else {
                    "\x1b[B"
                }
            }
            Key::Left => {
                if app {
                    "\x1bOD"
                } else {
                    "\x1b[D"
                }
            }
            Key::Right => {
                if app {
                    "\x1bOC"
                } else {
                    "\x1b[C"
                }
            }
            Key::Home => "\x1b[H",
            Key::End => "\x1b[F",
            Key::Insert => "\x1b[2~",
            Key::Page_Up => "\x1b[5~",
            Key::Page_Down => "\x1b[6~",
            Key::F1 => "\x1bOP",
            Key::F2 => "\x1bOQ",
            Key::F3 => "\x1bOR",
            Key::F4 => "\x1bOS",
            Key::F5 => "\x1b[15~",
            Key::F6 => "\x1b[17~",
            Key::F7 => "\x1b[18~",
            Key::F8 => "\x1b[19~",
            Key::F9 => "\x1b[20~",
            Key::F10 => "\x1b[21~",
            Key::F11 => "\x1b[23~",
            Key::F12 => "\x1b[24~",
            _ => "",
        };
        if !seq.is_empty() {
            self.send(seq.as_bytes());
            return;
        }
        if !ctrl
            && !alt
            && controller
                .current_event()
                .is_some_and(|e| self.im.filter_keypress(&e))
        {
            return;
        }
        if let Some(c) = key.to_unicode() {
            let mut bytes = Vec::new();
            if alt {
                bytes.push(27);
            }
            if ctrl {
                if !c.is_ascii() {
                    return;
                }
                bytes.push(if c == '?' {
                    127
                } else {
                    c.to_ascii_uppercase() as u8 & 31
                });
            } else {
                bytes.extend_from_slice(c.encode_utf8(&mut [0; 4]).as_bytes());
            }
            self.send(&bytes);
        }
    }
}

#[cfg(test)]
mod tests {
    use super::Replies;
    use std::sync::mpsc;

    #[test]
    fn cursor_report_tracks_colored_unicode_text() {
        let (tx, rx) = mpsc::channel();
        let mut parser = vt100::Parser::new_with_callbacks(24, 80, 10, Replies(tx));
        parser.process("\x1b[38;2;10;20;30m界\x1b[0m\x1b[6n".as_bytes());
        let cell = parser.screen().cell(0, 0).unwrap();
        assert_eq!(cell.contents(), "界");
        assert!(cell.is_wide());
        assert_eq!(cell.fgcolor(), vt100::Color::Rgb(10, 20, 30));
        assert_eq!(rx.try_recv().unwrap(), b"\x1b[1;3R");
    }
}
