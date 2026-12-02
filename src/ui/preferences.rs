use super::*;
use crate::session;
use std::time::{Duration, Instant};

impl Editor {
    pub(super) fn apply_text_options(&self) {
        self.refresh_read_only();
        for tab in self.tabs.borrow().iter() {
            tab.view
                .set_editing_options(self.auto_close.get(), self.whitespace.get());
            tab.source_buffer()
                .set_highlight_matching_brackets(self.bracket_matching.get() && tab.is_text());
            if let Some(viewer) = tab.viewer.borrow().as_ref() {
                viewer.set_zoom(self.zoom.get());
            }
            if let Some(preview) = tab.preview.borrow().as_ref() {
                preview.set_zoom(self.zoom.get());
            }
            tab.view
                .configure(self.spaces.get(), self.convert.get(), self.zoom.get());
            tab.view
                .set_indentation_options(self.auto_indent.get(), self.indent_guides.get());
        }
    }
    pub(super) fn set_zoom(&self, value: f64) {
        self.zoom.set(value.clamp(5.0, 800.0));
        self.zoom_input.set_value(self.zoom.get());
        self.apply_text_options();
    }
    pub(super) fn scroll_zoom(&self, delta: f64) {
        let now = Instant::now();
        if self
            .zoom_snap
            .get()
            .is_some_and(|t| now.duration_since(t) < Duration::from_millis(220))
        {
            return;
        }
        let old = self.zoom.get();
        let new = (old - delta * 5.0).clamp(5.0, 800.0);
        if (old < 100.0 && new >= 100.0) || (old > 100.0 && new <= 100.0) {
            self.zoom_snap.set(Some(now));
            self.set_zoom(100.0);
        } else {
            self.set_zoom(new);
        }
    }
    pub(super) fn recovery_key(&self) -> glib::KeyFile {
        let key = glib::KeyFile::new();
        key.set_integer("session", "version", 1);
        let tabs = self.tabs.borrow();
        key.set_integer("session", "count", tabs.len() as i32);
        key.set_integer(
            "session",
            "active",
            tabs.iter()
                .position(|t| Some(t.id) == self.active.get())
                .unwrap_or(0) as i32,
        );
        if let Some(path) = &*self.explorer.root.borrow() {
            session::set_path(&key, "session", "folder", path);
        }
        for (index, tab) in tabs.iter().enumerate() {
            let group = format!("tab-{index}");
            tab.document.borrow().write_recovery(&key, &group);
            key.set_string(&group, "name", &tab.name(&self.strings));
            key.set_boolean(&group, "unsupported", tab.unsupported.get());
            key.set_boolean(&group, "viewer", tab.media.get());
            if let Some(language) = tab.source_buffer().language() {
                key.set_string(&group, "syntax-language", &language.id());
            } else if tab.syntax_detected.get() {
                key.set_string(&group, "syntax-language", "plain");
            }
            key.set_integer(&group, "cursor", tab.view.buffer().cursor_position());
        }
        key
    }
    pub(super) fn save_recovery(&self) -> std::io::Result<()> {
        let dir = session::directory();
        let key = self.recovery_key();
        match self.session_id.borrow().as_deref() {
            Some(id) => crate::session_catalog::Entry::read(&dir, id)?.write(&dir, &key),
            None => session::write(&dir.join("session.ini"), &key),
        }
    }
    fn checkpoint(&self) -> std::io::Result<()> {
        if self.restore.get() && self.is_last_window() {
            self.final_recovery()?;
        }
        Ok(())
    }
    pub(super) fn sync_restore_options(&self) {
        for e in self.windows() {
            if e.window == self.window {
                continue;
            }
            e.restore.set(self.restore.get());
            e.autosave.set(self.autosave.get());
            e.autosave_failed.borrow_mut().clear();
            e.actions["restore-session"].set_state(&e.restore.get().to_variant());
            e.actions["enable-autosave"].set_state(&e.autosave.get().to_variant());
            e.refresh();
        }
    }
    pub(super) fn save_settings(&self) {
        let key = glib::KeyFile::new();
        key.set_boolean("settings", "md-live", self.live.get());
        key.set_boolean("settings", "only-view", self.only_view.get());
        key.set_boolean("settings", "disable-internet", self.internet_disabled.get());
        key.set_string(
            "settings",
            "input-method",
            if self.input_method.is_simple() {
                "simple"
            } else {
                "default"
            },
        );
        for (name, value) in [
            ("bracket-matching", self.bracket_matching.get()),
            ("whitespace", self.whitespace.get()),
            ("auto-close", self.auto_close.get()),
            ("trim-trailing", self.trim_trailing.get()),
        ] {
            key.set_boolean("settings", name, value);
        }
        key.set_boolean("settings", "wrap", self.wrap.get());
        key.set_boolean("settings", "numbers", self.line_numbers.get());
        key.set_boolean(
            "settings",
            "explorer",
            self.focus_snapshot
                .borrow()
                .as_ref()
                .map_or_else(|| self.explorer.panel.is_visible(), |s| s.explorer),
        );
        key.set_boolean("settings", "minimap", self.minimap.get());
        key.set_boolean("settings", "syntax", self.syntax_enabled.get());
        key.set_boolean("settings", "convert", self.convert.get());
        key.set_string("settings", "theme", &self.theme.borrow());
        key.set_boolean("settings", "auto-indent", self.auto_indent.get());
        key.set_boolean("settings", "indent-guides", self.indent_guides.get());
        key.set_integer("settings", "spaces", self.spaces.get() as i32);
        key.set_double("settings", "zoom", self.zoom.get());
        key.set_integer(
            "settings",
            "sidebar-width",
            self.focus_snapshot
                .borrow()
                .as_ref()
                .map_or(self.paned.position(), |s| s.sidebar_width),
        );
        key.set_string("settings", "language", &self.language.borrow());
        key.set_boolean("settings", "autosave", self.autosave.get());
        key.set_boolean("settings", "restore", self.restore.get());
        // A window only writes preferences changed since its own previous save.
        // Otherwise resizing an older window could undo another window's settings.
        let merged = session::load_settings().unwrap_or_default();
        let previous = self.previous_settings.borrow();
        let mut changed = false;
        for name in key.keys("settings").expect("settings group").iter() {
            let value = key.value("settings", name).expect("known key");
            if previous
                .as_ref()
                .and_then(|p| p.value("settings", name).ok())
                .as_ref()
                != Some(&value)
            {
                merged.set_value("settings", name, &value);
                changed = true;
            }
        }
        drop(previous);
        if !changed {
            return;
        }
        if let Err(e) = session::write(&session::settings_path(), &merged) {
            self.show_background_error(&e.to_string());
        } else {
            self.previous_settings.replace(Some(key));
        }
    }
    pub(super) fn show_background_error(&self, reason: &str) {
        let mut args = FluentArgs::new();
        args.set("reason", reason);
        self.notice
            .set_text(&self.strings.format("background-save-error", Some(&args)));
        self.notice.set_visible(true);
    }
    pub(super) fn setup_preferences(self: &Rc<Self>) {
        let settings = session::load_settings().ok();
        self.explorer.panel.set_visible(false);
        self.explorer.reveal.set_visible(true);
        if let Some(key) = settings {
            self.live.set(
                key.boolean("settings", "md-live")
                    .unwrap_or_else(|_| key.boolean("settings", "only-view").unwrap_or(false)),
            );
            self.internet_disabled
                .set(key.boolean("settings", "disable-internet").unwrap_or(false));
            self.only_view
                .set(key.boolean("settings", "only-view").unwrap_or(false));
            self.input_method.set_simple(
                key.string("settings", "input-method")
                    .is_ok_and(|value| value == "simple"),
            );
            for (name, setting, default) in [
                ("bracket-matching", &self.bracket_matching, true),
                ("whitespace", &self.whitespace, false),
                ("auto-close", &self.auto_close, false),
                ("trim-trailing", &self.trim_trailing, false),
            ] {
                setting.set(key.boolean("settings", name).unwrap_or(default));
            }
            self.syntax_enabled
                .set(key.boolean("settings", "syntax").unwrap_or(true));
            self.minimap
                .set(key.boolean("settings", "minimap").unwrap_or(false));
            self.wrap
                .set(key.boolean("settings", "wrap").unwrap_or(false));
            self.line_numbers
                .set(key.boolean("settings", "numbers").unwrap_or(true));
            self.convert
                .set(key.boolean("settings", "convert").unwrap_or(false));
            let theme = key
                .string("settings", "theme")
                .map(|v| v.to_string())
                .unwrap_or_else(|_| {
                    if key.has_key("settings", "light").unwrap_or(false) {
                        if key.boolean("settings", "light").unwrap_or(false) {
                            "light"
                        } else {
                            "dark"
                        }
                    } else {
                        "system"
                    }
                    .into()
                });
            self.theme
                .replace(if ["system", "light", "dark"].contains(&theme.as_str()) {
                    theme
                } else {
                    "system".into()
                });
            self.auto_indent
                .set(key.boolean("settings", "auto-indent").unwrap_or(true));
            self.indent_guides
                .set(key.boolean("settings", "indent-guides").unwrap_or(false));
            self.spaces
                .set(key.integer("settings", "spaces").unwrap_or(4).clamp(1, 8) as u32);
            let zoom = key.double("settings", "zoom").unwrap_or(100.0);
            self.zoom.set(if zoom.is_finite() {
                zoom.clamp(5.0, 800.0)
            } else {
                100.0
            });
            let visible = key.boolean("settings", "explorer").unwrap_or(false);
            self.explorer.panel.set_visible(visible);
            self.explorer.reveal.set_visible(!visible);
            self.paned.set_position(
                key.integer("settings", "sidebar-width")
                    .unwrap_or(250)
                    .clamp(80, 2000),
            );
            self.autosave
                .set(key.boolean("settings", "autosave").unwrap_or(false));
            self.restore
                .set(self.autosave.get() && key.boolean("settings", "restore").unwrap_or(false));
        }
        self.actions["enable-autosave"].set_state(&self.autosave.get().to_variant());
        self.actions["only-view"].set_state(&self.only_view.get().to_variant());
        self.actions["disable-internet"].set_state(&self.internet_disabled.get().to_variant());
        self.actions["input-method"].set_state(
            &if self.input_method.is_simple() {
                "simple"
            } else {
                "default"
            }
            .to_variant(),
        );
        self.actions["restore-session"].set_state(&self.restore.get().to_variant());
        for (name, value) in [
            ("bracket-matching", self.bracket_matching.get()),
            ("whitespace", self.whitespace.get()),
            ("auto-close", self.auto_close.get()),
            ("trim-trailing", self.trim_trailing.get()),
            ("minimap", self.minimap.get()),
            ("syntax-enable", self.syntax_enabled.get()),
            ("auto-indent", self.auto_indent.get()),
            ("indent-guides", self.indent_guides.get()),
            ("word-wrap", self.wrap.get()),
            ("line-numbers", self.line_numbers.get()),
            ("convert-tabs", self.convert.get()),
            ("show-explorer", self.explorer.panel.is_visible()),
        ] {
            self.actions[name].set_state(&value.to_variant());
        }
        self.zoom_input.set_value(self.zoom.get());
        self.spaces_input.set_value(self.spaces.get() as f64);
        for name in ["word-wrap", "line-numbers", "convert-tabs"] {
            let weak = Rc::downgrade(self);
            self.actions[name].connect_activate(move |_, _| {
                if let Some(e) = weak.upgrade() {
                    e.save_settings();
                }
            });
        }
        let weak = Rc::downgrade(self);
        self.paned.connect_position_notify(move |_| {
            if let Some(e) = weak.upgrade() {
                e.save_settings();
            }
        });
        for (input, is_zoom) in [(&self.zoom_input, true), (&self.spaces_input, false)] {
            let weak = Rc::downgrade(self);
            input.connect_value_changed(move |input| {
                if let Some(e) = weak.upgrade() {
                    if is_zoom {
                        e.zoom.set(input.value());
                    } else {
                        e.spaces.set(input.value_as_int() as u32);
                    }
                    e.apply_text_options();
                    e.update_footer();
                    e.save_settings();
                }
            });
        }
        let weak = Rc::downgrade(self);
        glib::timeout_add_local(Duration::from_millis(100), move || {
            let Some(e) = weak.upgrade() else {
                return glib::ControlFlow::Break;
            };
            if e.window.is_visible()
                && e.autosave.get()
                && !e.busy.get()
                && e.pending
                    .get()
                    .is_some_and(|t| t.elapsed() >= Duration::from_millis(600))
            {
                e.pending.set(None);
                e.autosave_now();
            }
            glib::ControlFlow::Continue
        });
    }
    pub(super) fn autosave_now(self: &Rc<Self>) {
        // Snapshot first: even a failed file write leaves recoverable text.
        if let Err(error) = self.checkpoint() {
            self.show_background_error(&error.to_string());
        }
        let tabs: Vec<_> = self
            .tabs
            .borrow()
            .iter()
            .filter(|tab| {
                let doc = tab.document.borrow();
                doc.is_dirty()
                    && doc.path.is_some()
                    && tab.is_text()
                    && !self.autosave_failed.borrow().contains(&tab.id)
            })
            .cloned()
            .collect();
        let jobs: Vec<_> = tabs
            .into_iter()
            .map(|tab| {
                self.trim_for_save(&tab, true);
                let doc = tab.document.borrow().clone();
                (tab.id, doc)
            })
            .collect();
        if jobs.is_empty() {
            return;
        }
        self.saving
            .borrow_mut()
            .extend(jobs.iter().map(|(id, _)| *id));
        self.update_footer();
        self.busy.set(true);
        let editor = self.clone();
        glib::spawn_future_local(async move {
            let result = gio::spawn_blocking(move || {
                jobs.into_iter()
                    .map(|(id, mut doc)| {
                        let result = doc.autosave();
                        (id, doc, result)
                    })
                    .collect::<Vec<_>>()
            })
            .await;
            match result {
                Ok(results) => {
                    for (id, doc, result) in results {
                        match result {
                            Ok(()) => {
                                if let Some(tab) = editor.tab(id) {
                                    tab.document.borrow_mut().accept_saved_snapshot(&doc);
                                }
                            }
                            Err(error) => {
                                editor.autosave_failed.borrow_mut().insert(id);
                                editor.show_background_error(&error.to_string());
                            }
                        }
                    }
                }
                Err(_) => editor.show_background_error("Autosave worker failed"),
            }
            editor.saving.borrow_mut().clear();
            editor.busy.set(false);
            editor.refresh();
            if let Err(error) = editor.checkpoint() {
                editor.show_background_error(&error.to_string());
            }
        });
    }
    pub(super) fn restore_startup(self: &Rc<Self>) {
        if !self.restore.get() {
            return;
        }
        if let Err(error) = self.load_last_session() {
            // Preserve unreadable recovery data.
            self.autosave.set(false);
            self.restore.set(false);
            self.actions["enable-autosave"].set_state(&false.to_variant());
            self.actions["restore-session"].set_state(&false.to_variant());
            self.show_background_error(&error.to_string());
        }
    }

    pub(super) fn decode_snapshot(
        key: &glib::KeyFile,
    ) -> Result<Vec<session::Recovered>, glib::Error> {
        if key.integer("session", "version")? != 1 {
            return Err(glib::Error::new(
                glib::KeyFileError::InvalidValue,
                "Unsupported recovery format",
            ));
        }
        let count = key.integer("session", "count")?;
        if !(0..=10000).contains(&count) {
            return Err(glib::Error::new(
                glib::KeyFileError::InvalidValue,
                "Invalid tab count",
            ));
        }
        (0..count)
            .map(|i| session::recover(key, &format!("tab-{i}")))
            .collect()
    }
    pub(super) fn apply_snapshot(
        self: &Rc<Self>,
        key: &glib::KeyFile,
        tabs: Vec<session::Recovered>,
    ) {
        // All incoming documents were validated before changing the current window.
        self.clear_workspace();
        if let Some(folder) = session::path(&key, "session", "folder").filter(|p| p.is_dir()) {
            self.load_folder(folder);
        }
        let mut ids = Vec::new();
        for recovered in tabs {
            let id = self.add_recovered(recovered);
            ids.push(id);
        }
        if let Some(id) = ids.get(key.integer("session", "active").unwrap_or(0).max(0) as usize) {
            self.select(*id);
        }
        if self.tabs.borrow().is_empty() {
            self.add_tab(Document::default());
        }
    }
    pub(super) fn add_recovered(self: &Rc<Self>, recovered: session::Recovered) -> u64 {
        let id = self.add_tab(recovered.document);
        let tab = self.tab(id).unwrap();
        tab.display_name.replace(recovered.name);
        if recovered.viewer {
            let e = self.clone();
            let path = tab.document.borrow().path.clone();
            tab.media.set(true);
            if let Some(path) = path {
                glib::spawn_future_local(async move {
                    e.load_viewer(id, path).await;
                });
            }
        }
        if let Some(language) = recovered.syntax_language {
            tab.source_buffer().set_language(
                sourceview5::LanguageManager::default()
                    .language(&language)
                    .as_ref(),
            );
            tab.syntax_detected.set(true);
            self.apply_syntax(&tab);
        }
        if recovered.unsupported {
            tab.mark_unsupported(&self.strings);
        }
        let buffer = tab.view.buffer();
        buffer.place_cursor(&buffer.iter_at_offset(recovered.cursor.clamp(0, buffer.char_count())));
        id
    }
}
