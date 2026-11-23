use super::*;
use crate::terminal::Terminal;
use std::time::Duration;

pub(super) struct Panel {
    pub split: gtk::Paned,
    pub book: gtk::Notebook,
    tabs: RefCell<Vec<Rc<Terminal>>>,
    serial: Cell<u64>,
    confirming: Cell<bool>,
}
impl Panel {
    pub fn new(top: &gtk::Box) -> Self {
        let split = gtk::Paned::new(gtk::Orientation::Vertical);
        split.set_start_child(Some(top));
        split.set_resize_end_child(false);
        split.set_wide_handle(true);
        split.set_vexpand(true);
        let book = gtk::Notebook::builder()
            .scrollable(true)
            .visible(false)
            .build();
        book.add_css_class("terminal-tabs");
        split.set_end_child(Some(&book));
        Self {
            split,
            book,
            tabs: RefCell::new(Vec::new()),
            serial: Cell::new(0),
            confirming: Cell::new(false),
        }
    }
    pub(super) fn current(&self) -> Option<Rc<Terminal>> {
        self.tabs
            .borrow()
            .get(self.book.current_page()? as usize)
            .cloned()
    }
    pub fn focused(&self) -> Option<Rc<Terminal>> {
        self.current()
            .filter(|t| self.book.is_visible() && t.view.has_focus())
    }
    pub fn set_light(&self, light: bool) {
        for terminal in self.tabs.borrow().iter() {
            terminal.set_light(light);
        }
    }
    pub fn busy(&self) -> bool {
        self.tabs.borrow().iter().any(|t| t.busy())
    }
}
impl Editor {
    pub(super) fn confirm_terminal(&self) -> gtk::AlertDialog {
        let dlg = gtk::AlertDialog::builder()
            .message(self.strings.text("terminal-confirm"))
            .modal(true)
            .build();
        dlg.set_buttons(&[
            &self.strings.text("cancel"),
            &self.strings.text("terminal-close"),
        ]);
        dlg.set_cancel_button(0);
        dlg.set_default_button(0);
        dlg
    }
    fn terminal_visible(&self, on: bool) {
        let p = &self.terminal;
        if on && !p.split.is_position_set() {
            p.split.set_position(p.split.height() * 2 / 3);
        }
        p.book.set_visible(on);
        self.actions["terminal-show"].set_state(&on.to_variant());
        self.actions["terminal-close"].set_enabled(on);
        if on {
            if let Some(t) = p.current() {
                t.view.grab_focus();
            }
        } else if let Some(tab) = self.current() {
            tab.view.grab_focus();
        }
    }
    pub(super) fn terminal_toggle(self: &Rc<Self>) {
        if self.terminal.tabs.borrow().is_empty() {
            self.terminal_new();
        } else {
            self.terminal_visible(!self.terminal.book.is_visible());
        }
    }
    pub(super) fn terminal_close(self: &Rc<Self>) {
        if self.terminal.book.is_visible() {
            if let Some(t) = self.terminal.current() {
                self.ask_close_terminal(t);
            }
        }
    }
    fn ask_close_terminal(self: &Rc<Self>, t: Rc<Terminal>) {
        if self.terminal.confirming.get() {
            return;
        }
        if !t.busy() {
            self.remove_terminal(&t);
            return;
        }
        self.terminal.confirming.set(true);
        let e = self.clone();
        glib::spawn_future_local(async move {
            let yes = e.confirm_terminal().choose_future(Some(&e.window)).await == Ok(1);
            e.terminal.confirming.set(false);
            if yes {
                e.remove_terminal(&t);
            } else if e.terminal.book.is_visible() {
                if let Some(current) = e.terminal.current() {
                    current.view.grab_focus();
                }
            }
        });
    }
    fn remove_terminal(&self, t: &Terminal) {
        let Some(index) = self.terminal.book.page_num(&t.view) else {
            return;
        };
        self.terminal.tabs.borrow_mut().remove(index as usize);
        self.terminal.book.remove_page(Some(index));
        if self.terminal.tabs.borrow().is_empty() {
            self.terminal_visible(false);
        } else if self.terminal.book.is_visible() {
            if let Some(t) = self.terminal.current() {
                t.view.grab_focus();
            }
        }
    }
    pub(super) fn terminal_new(self: &Rc<Self>) {
        let cwd = self
            .explorer
            .root
            .borrow()
            .clone()
            .unwrap_or_else(glib::home_dir);
        let t = match Terminal::new(&cwd) {
            Ok(t) => t,
            Err(message) => {
                let e = self.clone();
                glib::spawn_future_local(async move {
                    e.error(&message).await;
                });
                return;
            }
        };
        let p = &self.terminal;
        t.set_light(self.preview_light());
        let n = p.serial.get() + 1;
        p.serial.set(n);
        let label = gtk::Box::new(gtk::Orientation::Horizontal, 5);
        label.append(&gtk::Label::new(Some(&format!("{} {n}", t.name))));
        label.append(&t.dot);
        let close = gtk::Button::from_icon_name("window-close-symbolic");
        close.add_css_class("flat");
        close.set_tooltip_text(Some(&self.strings.text("terminal-close")));
        let weak = Rc::downgrade(self);
        let target = Rc::downgrade(&t);
        close.connect_clicked(move |_| {
            if let (Some(e), Some(t)) = (weak.upgrade(), target.upgrade()) {
                e.ask_close_terminal(t);
            }
        });
        label.append(&close);
        p.tabs.borrow_mut().push(t.clone());
        let index = p.book.append_page(&t.view, Some(&label));
        self.terminal_visible(true);
        p.book.set_current_page(Some(index));
        t.view.grab_focus();
        let weak = Rc::downgrade(self);
        let target = Rc::downgrade(&t);
        let mut tick = 0;
        glib::timeout_add_local(Duration::from_millis(32), move || {
            let (Some(e), Some(t)) = (weak.upgrade(), target.upgrade()) else {
                return glib::ControlFlow::Break;
            };
            if t.poll() {
                e.remove_terminal(&t);
                return glib::ControlFlow::Break;
            }
            if tick == 0 && e.terminal.book.is_visible() {
                t.dot.set_visible(t.busy());
            }
            tick = (tick + 1) % 10;
            glib::ControlFlow::Continue
        });
    }
    pub(super) fn setup_terminal(self: &Rc<Self>) {
        let plus = gtk::Button::with_label("+");
        plus.add_css_class("flat");
        plus.set_action_name(Some("win.terminal-new"));
        plus.set_tooltip_text(Some(&self.strings.text("terminal-new")));
        self.terminal
            .book
            .set_action_widget(&plus, gtk::PackType::End);
        self.terminal.book.connect_switch_page(|_, view, _| {
            let v = view.downgrade();
            glib::idle_add_local_once(move || {
                if let Some(v) = v.upgrade().filter(|v| v.is_mapped()) {
                    v.grab_focus();
                }
            });
        });
        self.actions["terminal-close"].set_enabled(false);
    }
}
