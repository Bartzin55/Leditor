use super::*;
use sourceview5::prelude::ViewExt;

impl Editor {
    pub(super) fn toggle_only_view(&self) {
        self.only_view.set(!self.only_view.get());
        self.actions["only-view"].set_state(&self.only_view.get().to_variant());
        for tab in self.tabs.borrow().iter() {
            tab.view.completion().hide();
        }
        self.presentation_changed();
    }
    pub(super) fn presentation_changed(&self) {
        self.refresh();
        if self.current().is_some_and(|tab| tab.is_preview()) {
            if self.search.bar.is_visible() {
                self.close_search();
            }
            if self.goto.bar.is_visible() {
                self.close_goto();
            }
        }
        if let Some(tab) = self.current() {
            if tab.is_preview() {
                tab.preview_scroll.grab_focus();
            } else {
                tab.view.grab_focus();
            }
        }
        self.save_settings();
    }
    pub(super) fn refresh_read_only(&self) {
        let active = self.only_view.get();
        self.actions["md-live"].set_state(&self.live.get().to_variant());
        let resource = if self.live.get() {
            "/io/github/leditor/Leditor/icons/md-live.png"
        } else {
            "/io/github/leditor/Leditor/icons/md-source.png"
        };
        if self.live_icon.resource().as_deref() != Some(resource) {
            self.live_icon.set_resource(Some(resource));
        }
        self.view_button.set_icon_name(if active {
            "document-edit-symbolic"
        } else {
            "view-reveal-symbolic"
        });
        let tooltip = self.strings.text(if active {
            "resume-editing"
        } else {
            "only-view"
        });
        self.view_button.set_tooltip_text(Some(&tooltip));
        self.view_button
            .update_property(&[gtk::accessible::Property::Label(&tooltip)]);
        for tab in self.tabs.borrow().iter() {
            let path = tab.document.borrow().path.clone();
            let render =
                self.live.get() && tab.is_text() && crate::markdown::is_markdown(path.as_deref());
            tab.live_state.set_enabled(self, tab, render && !active);
            let markdown = active && render;
            if markdown {
                let rebuild = tab.preview.borrow().as_ref().is_none_or(|preview| {
                    preview.source_path != path
                        || preview.project_path != *self.explorer.root.borrow()
                        || preview.internet_disabled != self.internet_disabled.get()
                });
                if rebuild {
                    if !tab.is_preview() {
                        tab.edit_position.set((
                            tab.scroll.hadjustment().value(),
                            tab.scroll.vadjustment().value(),
                        ));
                    }
                    let preview = crate::markdown::MarkdownPreview::new(
                        &tab.document.borrow().text,
                        path,
                        &tab.preview_scroll,
                        &self.strings,
                        self.explorer.root.borrow().clone(),
                        self.internet_disabled.get(),
                    );
                    preview.set_zoom(self.zoom.get());
                    preview.set_theme(self.preview_light());
                    // Keep focus on a retained widget while replacing labels.
                    // Otherwise GTK may traverse the removed focused link.
                    if gtk::prelude::GtkWindowExt::focus(&self.window)
                        .is_some_and(|focus| focus.is_ancestor(&tab.preview_scroll))
                    {
                        tab.preview_scroll.grab_focus();
                    }
                    tab.preview_scroll.set_child(Some(&preview.content));
                    tab.preview.replace(Some(preview));
                }
                // Retain the source view's parent and scroll adjustments. A
                // GtkSourceMap tracks those adjustments even while hidden.
                tab.editor_area.set_visible(false);
                tab.preview_scroll.set_visible(true);
            } else {
                let old_preview = tab.preview.borrow_mut().take();
                if old_preview.is_none() {
                    continue;
                }
                tab.preview_scroll.set_visible(false);
                tab.preview_scroll.set_child(gtk::Widget::NONE);
                tab.editor_area.set_visible(true);
                tab.set_wrap(self.wrap.get());
                let scroll = tab.scroll.downgrade();
                let (x, y) = tab.edit_position.get();
                glib::idle_add_local_once(move || {
                    if let Some(scroll) = scroll.upgrade() {
                        scroll.hadjustment().set_value(x);
                        scroll.vadjustment().set_value(y);
                    }
                });
            }
            tab.minimap
                .set_visible(self.minimap.get() && tab.is_text() && !markdown);
        }
    }
    pub(super) fn preview_light(&self) -> bool {
        let theme = self.theme.borrow();
        theme.as_str() == "light" || (theme.as_str() == "system" && !self.system_dark.get())
    }
}
