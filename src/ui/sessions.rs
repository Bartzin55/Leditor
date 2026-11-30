use super::*;
use crate::{
    session,
    session_catalog::{self as catalog, Entry},
};
use std::{io, rc::Weak};

#[derive(Clone, Debug)]
pub(super) enum Command {
    Save(bool),
    Open(Option<String>),
    Manage,
}

thread_local! {
    static WINDOWS: RefCell<Vec<Weak<Editor>>> = const { RefCell::new(Vec::new()) };
}

pub(super) fn register(editor: &Rc<Editor>) {
    WINDOWS.with_borrow_mut(|windows| windows.push(Rc::downgrade(editor)));
}
pub(super) fn editors(app: &gtk::Application) -> Vec<Rc<Editor>> {
    WINDOWS.with_borrow_mut(|windows| {
        windows.retain(|w| {
            w.upgrade()
                .is_some_and(|e| e.window.application().is_some())
        });
        windows
            .iter()
            .filter_map(Weak::upgrade)
            .filter(|e| e.window.application().as_ref() == Some(app))
            .collect()
    })
}

impl Editor {
    pub(super) fn windows(&self) -> Vec<Rc<Editor>> {
        self.window
            .application()
            .map(|app| editors(&app))
            .unwrap_or_default()
    }
    pub(super) fn is_last_window(&self) -> bool {
        self.windows().len() == 1
    }
    pub(super) fn final_recovery(&self) -> io::Result<()> {
        self.save_recovery()?;
        catalog::remember(&session::directory(), self.session_id.borrow().as_deref())
    }

    pub(super) fn update_recent(&self) {
        match catalog::list(&session::directory()) {
            Ok(entries) => self.fill_recent(&entries),
            Err(e) => self.show_background_error(&e.to_string()),
        }
    }
    fn fill_recent(&self, entries: &[Entry]) {
        self.recent_menu.remove_all();
        for entry in entries.iter().filter(|e| e.opened > 0).take(10) {
            let item = gio::MenuItem::new(Some(&entry.name), None);
            item.set_action_and_target_value(
                Some("win.session-open"),
                Some(&entry.id.to_variant()),
            );
            self.recent_menu.append_item(&item);
        }
    }

    fn notify_catalog(&self) {
        match catalog::list(&session::directory()) {
            Ok(entries) => {
                for e in self.windows() {
                    e.fill_recent(&entries);
                    e.refresh();
                }
            }
            Err(e) => self.show_background_error(&e.to_string()),
        }
    }

    pub(super) fn clear_workspace(self: &Rc<Self>) {
        self.close_search();
        self.close_goto();
        self.active.set(None);
        let old = std::mem::take(&mut *self.tabs.borrow_mut());
        for tab in old {
            self.tabs_box.remove(&tab.header);
            self.stack.remove(&tab.content);
        }
        self.autosave_failed.borrow_mut().clear();
        self.explorer.root.take();
        self.explorer.expanded.borrow_mut().clear();
        self.explorer.selected.take();
        self.refresh_explorer();
    }

    pub(super) fn move_to_window(self: &Rc<Self>, id: u64) {
        let (Some(tab), Some(app)) = (self.tab(id), self.window.application()) else {
            return;
        };
        let other = super::create(&app);
        other.clear_workspace();
        other.add_recovered(session::Recovered {
            document: tab.document.borrow().clone(),
            name: tab.display_name.borrow().clone(),
            unsupported: tab.unsupported.get(),
            viewer: tab.media.get(),
            cursor: tab.view.buffer().cursor_position(),
            syntax_language: tab
                .source_buffer()
                .language()
                .map(|l| l.id().to_string())
                .or_else(|| tab.syntax_detected.get().then(|| "plain".to_owned())),
        });
        self.remove_tab(id);
    }

    pub(super) fn load_last_session(self: &Rc<Self>) -> io::Result<()> {
        let dir = session::directory();
        let id = catalog::last(&dir)?;
        let path = catalog::path(&dir, id.as_deref())?;
        if path.try_exists()? {
            let key = session::read(&path).map_err(io::Error::other)?;
            let tabs = Self::decode_snapshot(&key).map_err(io::Error::other)?;
            if let Some(id) = &id {
                let mut entry = Entry::metadata(id, &key)?;
                entry.opened = glib::real_time();
                entry.write(&dir, &key)?;
            }
            self.session_id.replace(id);
            self.apply_snapshot(&key, tabs);
        }
        Ok(())
    }

    fn owner(&self, id: &str) -> Option<Rc<Editor>> {
        self.windows()
            .into_iter()
            .find(|e| e.session_id.borrow().as_deref() == Some(id))
    }

    async fn switch_session(self: &Rc<Self>, target: Option<String>) -> io::Result<()> {
        if let Some(owner) = target.as_deref().and_then(|id| self.owner(id)) {
            let dir = session::directory();
            if let Some(id) = &target {
                let key =
                    session::read(&catalog::path(&dir, Some(id))?).map_err(io::Error::other)?;
                let mut entry = Entry::metadata(id, &key)?;
                entry.opened = glib::real_time();
                entry.write(&dir, &key)?;
                self.notify_catalog();
            }
            owner.window.present();
            return Ok(());
        }
        if target.is_none() && self.session_id.borrow().is_none() {
            return Ok(());
        }
        let dir = session::directory();
        if self.restore.get() && (self.is_last_window() || self.session_id.borrow().is_some()) {
            self.save_recovery()?;
        } else {
            let old = self.tabs.borrow().clone();
            for tab in old {
                if !self.confirm_close(&tab).await {
                    return Ok(());
                }
            }
        }
        // Recheck ownership and read the target after any modal prompt.
        if let Some(owner) = target.as_deref().and_then(|id| self.owner(id)) {
            owner.window.present();
            return Ok(());
        }
        let path = catalog::path(&dir, target.as_deref())?;
        let key = if target.is_none() && !path.try_exists()? {
            let empty = glib::KeyFile::new();
            empty.set_integer("session", "version", 1);
            empty.set_integer("session", "count", 0);
            empty
        } else {
            session::read(&path).map_err(io::Error::other)?
        };
        let tabs = Self::decode_snapshot(&key).map_err(io::Error::other)?;
        if let Some(id) = &target {
            let mut entry = Entry::metadata(id, &key)?;
            entry.opened = glib::real_time();
            entry.write(&dir, &key)?;
        }
        self.apply_snapshot(&key, tabs);
        self.session_id.replace(target);
        self.notify_catalog();
        if self.restore.get() && self.is_last_window() {
            catalog::remember(&dir, self.session_id.borrow().as_deref())?;
        }
        Ok(())
    }

    async fn save_session(&self, save_as: bool) -> io::Result<()> {
        let dir = session::directory();
        let current = self.session_id.borrow().clone();
        if current.is_some() && !save_as {
            return self.save_recovery();
        }
        let initial = current
            .as_deref()
            .map(|id| Entry::read(&dir, id))
            .transpose()?;
        let Some(name) = self
            .name_dialog(
                &self.strings.text(if save_as {
                    "session-save-as"
                } else {
                    "session-save"
                }),
                initial.as_ref().map_or("", |e| e.name.as_str()),
            )
            .await
        else {
            return Ok(());
        };
        let entries = catalog::list(&dir)?;
        let name = if name.trim().is_empty() {
            catalog::available_name(&entries, |n| {
                format!("{} {n}", self.strings.text("session-label"))
            })
        } else {
            name.trim().to_owned()
        };
        if let Some(existing) = entries.iter().find(|e| catalog::same_name(&e.name, &name)) {
            if Some(&existing.id) == current.as_ref() {
                return self.save_recovery();
            }
            return Err(io::Error::new(
                io::ErrorKind::AlreadyExists,
                self.strings.text("session-name-used"),
            ));
        }
        if current.is_none() && self.restore.get() && self.is_last_window() {
            self.save_recovery()?;
        }
        let mut entry = Entry::new(name);
        entry.opened = glib::real_time();
        entry.write(&dir, &self.recovery_key())?;
        self.session_id.replace(Some(entry.id.clone()));
        self.notify_catalog();
        if self.restore.get() && self.is_last_window() {
            catalog::remember(&dir, Some(&entry.id))?;
        }
        Ok(())
    }

    pub(super) async fn session_command(self: &Rc<Self>, command: Command) -> io::Result<()> {
        match command {
            Command::Open(id) => self.switch_session(id).await,
            Command::Save(as_new) => self.save_session(as_new).await,
            Command::Manage => self.manage_sessions().await,
        }
    }
}

#[allow(deprecated)] // GtkDialog supplies a portable modal response future.
impl Editor {
    async fn manage_sessions(self: &Rc<Self>) -> io::Result<()> {
        let dialog = gtk::Dialog::builder()
            .title(self.strings.text("session-manage"))
            .transient_for(&self.window)
            .modal(true)
            .default_width(680)
            .default_height(400)
            .build();
        let column = gtk::Box::new(gtk::Orientation::Vertical, 8);
        column.set_margin_top(12);
        column.set_margin_bottom(12);
        column.set_margin_start(12);
        column.set_margin_end(12);
        let search = gtk::SearchEntry::builder()
            .placeholder_text(self.strings.text("session-search"))
            .build();
        let body = gtk::Box::new(gtk::Orientation::Horizontal, 12);
        column.append(&body);
        let table = gtk::Box::new(gtk::Orientation::Vertical, 4);
        table.set_hexpand(true);
        body.append(&table);
        table.append(&search);
        let headings = session_row(
            &self.strings.text("session-label"),
            &self.strings.text("session-opened"),
        );
        headings.add_css_class("heading");
        table.append(&headings);
        let list = gtk::ListBox::new();
        list.set_activate_on_single_click(false);
        list.set_show_separators(true);
        let scroll = gtk::ScrolledWindow::builder()
            .child(&list)
            .vexpand(true)
            .hexpand(true)
            .build();
        table.append(&scroll);
        let controls = gtk::Box::new(gtk::Orientation::Vertical, 8);
        controls.set_valign(gtk::Align::Center);
        body.append(&controls);
        for (i, key) in ["session-open", "rename", "duplicate", "delete"]
            .iter()
            .enumerate()
        {
            let button = gtk::Button::with_label(&self.strings.text(key));
            let weak = dialog.downgrade();
            button.connect_clicked(move |_| {
                if let Some(dlg) = weak.upgrade() {
                    dlg.response(gtk::ResponseType::Other(i as u16));
                }
            });
            controls.append(&button);
        }
        let weak = controls.downgrade();
        list.connect_row_selected(move |_, row| {
            if let Some(w) = weak.upgrade() {
                w.set_sensitive(row.is_some());
            }
        });
        let weak = dialog.downgrade();
        list.connect_row_activated(move |_, _| {
            if let Some(dlg) = weak.upgrade() {
                dlg.response(gtk::ResponseType::Other(0));
            }
        });
        let weak = list.downgrade();
        search.connect_search_changed(move |entry| {
            if let Some(list) = weak.upgrade() {
                list.invalidate_filter();
                if let Some(row) = list.selected_row() {
                    if !row_matches(&row, entry.text().as_str()) {
                        list.unselect_all();
                    }
                }
            }
        });
        let weak = search.downgrade();
        list.set_filter_func(move |row| {
            weak.upgrade()
                .is_some_and(|entry| row_matches(row, entry.text().as_str()))
        });
        dialog.content_area().append(&column);
        search.grab_focus();
        let dir = session::directory();
        let mut selection = self.session_id.borrow().clone();
        let mut open = None;
        let result = async {
            loop {
                while let Some(row) = list.first_child() {
                    list.remove(&row);
                }
                controls.set_sensitive(false);
                let entries = catalog::list(&dir)?;
                for entry in &entries {
                    let date = (entry.opened > 0)
                        .then(|| glib::DateTime::from_unix_local(entry.opened / 1_000_000).ok())
                        .flatten()
                        .and_then(|d| d.format("%x %H:%M").ok());
                    let row = gtk::ListBoxRow::new();
                    row.set_child(Some(&session_row(
                        &entry.name,
                        date.as_deref().unwrap_or("—"),
                    )));
                    list.append(&row);
                    if selection.as_ref() == Some(&entry.id)
                        && row_matches(&row, search.text().as_str())
                    {
                        list.select_row(Some(&row));
                    }
                }
                let gtk::ResponseType::Other(action) = dialog.run_future().await else {
                    break;
                };
                let Some(row) = list.selected_row() else {
                    continue;
                };
                let Some(entry) = entries.get(row.index() as usize) else {
                    continue;
                };
                selection = Some(entry.id.clone());
                if action == 0 {
                    open = selection.clone();
                    break;
                }
                // Close the management dialog while showing a sibling modal prompt.
                dialog.set_visible(false);
                if let Err(e) = self.modify_preset(action, entry).await {
                    self.error(&e.to_string()).await;
                }
            }
            Ok::<(), io::Error>(())
        }
        .await;
        dialog.close();
        result?;
        if let Some(id) = open {
            self.switch_session(Some(id)).await?;
        }
        Ok(())
    }

    async fn modify_preset(&self, action: u16, selected: &Entry) -> io::Result<()> {
        let dir = session::directory();
        let path = catalog::path(&dir, Some(&selected.id))?;
        if action == 3 {
            let dialog = gtk::AlertDialog::builder()
                .message(self.strings.text("session-delete-confirm"))
                .detail(&selected.name)
                .buttons([self.strings.text("cancel"), self.strings.text("delete")])
                .default_button(0)
                .cancel_button(0)
                .modal(true)
                .build();
            if dialog.choose_future(Some(&self.window)).await == Ok(1) {
                std::fs::remove_file(path)?;
                if let Some(owner) = self.owner(&selected.id) {
                    owner.session_id.take();
                }
                self.notify_catalog();
            }
            return Ok(());
        }
        let name = if action == 1 {
            let Some(name) = self
                .name_dialog(&self.strings.text("rename"), &selected.name)
                .await
            else {
                return Ok(());
            };
            if name.trim().is_empty() {
                return Ok(());
            }
            Some(name.trim().to_owned())
        } else {
            None
        };
        let key = session::read(&path).map_err(io::Error::other)?;
        let mut entry = Entry::metadata(&selected.id, &key)?;
        let entries = catalog::list(&dir)?;
        if let Some(name) = name {
            if entries
                .iter()
                .any(|e| e.id != selected.id && catalog::same_name(&e.name, &name))
            {
                return Err(io::Error::new(
                    io::ErrorKind::AlreadyExists,
                    self.strings.text("session-name-used"),
                ));
            }
            entry.name = name;
        } else {
            let suffix = self.strings.text("copy-suffix");
            entry = Entry::new(catalog::available_name(&entries, |i| {
                format!("{} ({suffix} {i})", entry.name)
            }));
        }
        entry.write(&dir, &key)?;
        self.notify_catalog();
        Ok(())
    }
}

fn session_row(name: &str, date: &str) -> gtk::Box {
    let row = gtk::Box::new(gtk::Orientation::Horizontal, 12);
    let title = gtk::Label::builder()
        .label(name)
        .xalign(0.0)
        .hexpand(true)
        .ellipsize(gtk::pango::EllipsizeMode::End)
        .build();
    row.append(&title);
    let last = gtk::Label::builder()
        .label(date)
        .width_chars(17)
        .xalign(0.0)
        .build();
    row.append(&last);
    row
}
fn row_matches(row: &gtk::ListBoxRow, query: &str) -> bool {
    row.child()
        .and_then(|w| w.first_child())
        .and_downcast::<gtk::Label>()
        .is_some_and(|l| l.text().to_lowercase().contains(&query.to_lowercase()))
}
