use super::*;
#[derive(Clone)]
pub(super) struct FocusSnapshot {
    pub explorer: bool,
    pub sidebar_width: i32,
    fullscreen: bool,
}
impl Editor {
    pub(super) fn pointer_over_explorer(&self) -> bool {
        self.explorer.panel.is_mapped() && self.explorer.pointer_inside.get()
    }
    pub(super) fn setup_focus(self: &Rc<Self>, root: &gtk::Box) {
        let motion = gtk::EventControllerMotion::new();
        let weak = Rc::downgrade(self);
        motion.connect_motion(move |_, _, y| {
            if let Some(e) = weak.upgrade().filter(|e| e.focus_mode.get()) {
                if y <= 4.0 {
                    e.menubar.set_visible(true);
                    e.toolbar.set_visible(true);
                    e.tab_bar.set_visible(true);
                } else if y
                    > (e.menubar.height() + e.toolbar.height() + e.tab_bar.height() + 16) as f64
                {
                    e.menubar.set_visible(false);
                    e.toolbar.set_visible(false);
                    e.tab_bar.set_visible(false);
                }
            }
        });
        root.add_controller(motion);
        // Only actual pointer motion changes the keyboard target. A shortcut can
        // still focus a search field or open a terminal under a stationary pointer.
        let hover = gtk::EventControllerMotion::new();
        hover.set_propagation_phase(gtk::PropagationPhase::Capture);
        let weak = Rc::downgrade(self);
        let last_position = Cell::new(None);
        hover.connect_motion(move |controller, x, y| {
            if last_position.replace(Some((x, y))) == Some((x, y)) {
                return;
            }
            let Some(e) = weak.upgrade() else { return };
            if !e.window.is_active()
                || e.busy.get()
                || controller
                    .current_event()
                    .is_none_or(|event| event.event_type() != gtk::gdk::EventType::MotionNotify)
                || controller.current_event_state().intersects(
                    gtk::gdk::ModifierType::BUTTON1_MASK
                        | gtk::gdk::ModifierType::BUTTON2_MASK
                        | gtk::gdk::ModifierType::BUTTON3_MASK,
                )
            {
                return;
            }
            let Some(widget) = controller
                .widget()
                .and_then(|root| root.pick(x, y, gtk::PickFlags::DEFAULT))
            else {
                return;
            };
            if widget.ancestor(gtk::Popover::static_type()).is_some() {
                return;
            }
            let inside = |region: &gtk::Widget| widget == *region || widget.is_ancestor(region);
            if inside(e.explorer.panel.upcast_ref()) {
                if gtk::prelude::GtkWindowExt::focus(&e.window)
                    .is_some_and(|w| w == e.explorer.panel || w.is_ancestor(&e.explorer.panel))
                {
                    return;
                }
                let mut row = e.explorer.rows.first_child();
                while let Some(w) = row {
                    if w.has_css_class("selected") {
                        w.grab_focus();
                        return;
                    }
                    row = w.next_sibling();
                }
                e.explorer.panel.grab_focus();
                e.explorer.focused.set(true);
                e.refresh();
            } else if let Some(t) = e.terminal.current().filter(|t| inside(t.view.upcast_ref())) {
                if !t.view.has_focus() {
                    e.explorer.focused.set(false);
                    t.view.grab_focus();
                    e.refresh();
                }
            } else if inside(e.stack.upcast_ref()) {
                if let Some(tab) = e.current() {
                    let target: &gtk::Widget = if tab.is_preview() {
                        tab.preview_scroll.upcast_ref()
                    } else if tab.is_text() {
                        tab.view.upcast_ref()
                    } else {
                        tab.scroll.upcast_ref()
                    };
                    if !target.has_focus()
                        && !gtk::prelude::GtkWindowExt::focus(&e.window)
                            .is_some_and(|w| w.is_ancestor(target))
                    {
                        e.explorer.focused.set(false);
                        target.grab_focus();
                    }
                }
            }
        });
        root.add_controller(hover);
        let keys = gtk::EventControllerKey::new();
        keys.set_propagation_phase(gtk::PropagationPhase::Capture);
        let weak = Rc::downgrade(self);
        keys.connect_key_pressed(move |controller, key, _, state| {
            use gtk::gdk::{Key, ModifierType};
            let Some(editor) = weak.upgrade() else {
                return glib::Propagation::Proceed;
            };
            let modifiers = state & gtk::accelerator_get_default_mod_mask();
            if let Some(terminal) = editor.terminal.focused() {
                let action = match (key, modifiers) {
                    (Key::j, ModifierType::CONTROL_MASK) => Some("terminal-show"),
                    (Key::t, ModifierType::CONTROL_MASK) => Some("terminal-new"),
                    (Key::Delete, ModifierType::ALT_MASK) => Some("terminal-close"),
                    (Key::f, ModifierType::CONTROL_MASK) => Some("find-replace"),
                    (Key::g, ModifierType::CONTROL_MASK) => Some("go-to-line"),
                    _ => None,
                };
                if let Some(name) = action {
                    editor.actions[name].activate(None);
                } else {
                    terminal.key(controller, key, state);
                }
                return glib::Propagation::Stop;
            }
            let explorer = editor.pointer_over_explorer();
            let row_focused = gtk::prelude::GtkWindowExt::focus(&editor.window)
                .is_some_and(|focus| focus.is_ancestor(&editor.explorer.panel));
            if explorer || row_focused {
                let clipboard = match (key, modifiers) {
                    (Key::c, ModifierType::CONTROL_MASK) => Some("copy"),
                    (Key::x, ModifierType::CONTROL_MASK) => Some("cut"),
                    (Key::v, ModifierType::CONTROL_MASK) => Some("paste"),
                    _ => None,
                };
                if let Some(action) = clipboard {
                    if !editor.busy.get()
                        && (explorer || action == "copy" || !editor.only_view.get())
                    {
                        editor.edit_clipboard(action, explorer);
                    }
                    return glib::Propagation::Stop;
                }
                if key == Key::Delete && modifiers.is_empty() {
                    if explorer {
                        let selected = editor.explorer.selected.borrow().clone();
                        if let Some(path) = selected {
                            editor.operation(Operation::Delete(path));
                        }
                    } else if let Some(tab) = editor
                        .current()
                        .filter(|t| t.is_text() && t.view.is_editable() && !editor.busy.get())
                    {
                        tab.view.emit_delete_from_cursor(gtk::DeleteType::Chars, 1);
                    }
                    return glib::Propagation::Stop;
                }
            }
            if key == gtk::gdk::Key::Escape {
                if let Some(e) = weak.upgrade() {
                    if e.focus_mode.get() {
                        e.toggle_focus();
                        return glib::Propagation::Stop;
                    }
                    if e.goto.bar.is_visible() {
                        e.close_goto();
                        return glib::Propagation::Stop;
                    }
                    if e.search.bar.is_visible() {
                        e.close_search();
                        return glib::Propagation::Stop;
                    }
                }
            }
            glib::Propagation::Proceed
        });
        self.window.add_controller(keys);
        let weak = Rc::downgrade(self);
        self.window.connect_fullscreened_notify(move |w| {
            if !w.is_fullscreen() {
                if let Some(e) = weak.upgrade().filter(|e| e.focus_mode.get()) {
                    e.toggle_focus();
                }
            }
        });
    }
    pub(super) fn toggle_focus(&self) {
        if !self.focus_mode.get() {
            self.focus_snapshot.replace(Some(FocusSnapshot {
                explorer: self.explorer.panel.is_visible(),
                sidebar_width: self.paned.position(),
                fullscreen: self.window.is_fullscreen(),
            }));
            self.focus_mode.set(true);
            self.explorer.panel.set_visible(false);
            self.explorer.reveal.set_visible(false);
            self.menubar.set_visible(false);
            self.toolbar.set_visible(false);
            self.tab_bar.set_visible(false);
            self.footer.set_visible(false);
            for tab in self.tabs.borrow().iter() {
                tab.view.set_line_numbers(false);
            }
            self.window.fullscreen();
        } else {
            self.focus_mode.set(false);
            let snapshot = self.focus_snapshot.borrow().clone();
            if let Some(s) = snapshot {
                self.explorer.panel.set_visible(s.explorer);
                self.explorer.reveal.set_visible(!s.explorer);
                self.paned.set_position(s.sidebar_width);
                if !s.fullscreen {
                    self.window.unfullscreen();
                }
            }
            self.menubar.set_visible(true);
            self.toolbar.set_visible(true);
            self.tab_bar.set_visible(true);
            self.footer.set_visible(true);
            for tab in self.tabs.borrow().iter() {
                tab.view.set_line_numbers(self.line_numbers.get());
            }
            self.focus_snapshot.replace(None);
        }
        self.actions["focus"].set_state(&self.focus_mode.get().to_variant());
        self.refresh();
    }
}
