use crate::{popups, shortcuts::SHORTCUTS, tab::Tab};
use fluent_bundle::FluentArgs;
use gtk::{gio, glib, prelude::*};
use leditor::{
    document::{same_path, Document, OpenError},
    i18n::I18n,
};
use sourceview5::prelude::BufferExt;
#[cfg(test)]
use std::path::PathBuf;
#[path = "ui/explorer.rs"]
mod explorer;
use explorer::{Explorer, Operation};
mod editing;
mod enhancements;
mod focus;
mod goto;
mod markdown_actions;
mod markdown_edit;
pub(crate) mod markdown_live;
mod menu;
mod preferences;
mod read_only;
#[cfg(test)]
#[path = "ui_resize_tests.rs"]
mod resize_tests;
mod search;
mod sessions;
mod syntax;
#[path = "ui/tab_actions.rs"]
mod tab_actions;
mod terminal_panel;
mod theme;
use std::{
    cell::{Cell, RefCell},
    collections::BTreeMap,
    rc::Rc,
};

#[derive(Clone, Debug)]
enum Intent {
    New,
    Open,
    Close(u64),
    Save(u64),
    SaveAs(u64),
    SaveAll,
    Quit,
    Session(sessions::Command),
    Operation(Operation),
}
struct Editor {
    session_id: RefCell<Option<String>>,
    recent_menu: gio::Menu,
    previous_settings: RefCell<Option<glib::KeyFile>>,
    terminal: terminal_panel::Panel,
    live: Cell<bool>,
    live_icon: gtk::Image,
    only_view: Cell<bool>,
    internet_disabled: Cell<bool>,
    toolbar: gtk::Box,
    view_button: gtk::Button,
    input_method: Rc<crate::input_method::InputMethod>,
    search: search::SearchBar,
    goto: goto::GoToBar,
    bracket_matching: Cell<bool>,
    whitespace: Cell<bool>,
    auto_close: Cell<bool>,
    trim_trailing: Cell<bool>,
    syntax_enabled: Cell<bool>,
    minimap: Cell<bool>,
    focus_mode: Cell<bool>,
    focus_snapshot: RefCell<Option<focus::FocusSnapshot>>,
    menubar: gtk::PopoverMenuBar,
    footer: gtk::CenterBox,
    system_dark: Cell<bool>,
    applying_theme: Cell<bool>,
    #[cfg(target_os = "linux")]
    portal: RefCell<Option<gio::DBusProxy>>,
    window: gtk::ApplicationWindow,
    explorer: Explorer,
    stack: gtk::Stack,
    tab_bar: gtk::Box,
    tabs_box: gtk::Box,
    plus: gtk::Button,
    tabs: RefCell<Vec<Rc<Tab>>>,
    active: Cell<Option<u64>>,
    next_id: Cell<u64>,
    busy: Cell<bool>,
    wrap: Cell<bool>,
    line_numbers: Cell<bool>,
    autosave: Cell<bool>,
    restore: Cell<bool>,
    convert: Cell<bool>,
    spaces: Cell<u32>,
    zoom: Cell<f64>,
    zoom_snap: Cell<Option<std::time::Instant>>,
    pending: Cell<Option<std::time::Instant>>,
    autosave_failed: RefCell<std::collections::BTreeSet<u64>>,
    notice: gtk::Label,
    zoom_input: gtk::SpinButton,
    spaces_input: gtk::SpinButton,
    footer_left: gtk::Label,
    footer_right: gtk::Label,
    footer_pending: gtk::Label,
    footer_spinner: gtk::Spinner,
    saving: RefCell<std::collections::BTreeSet<u64>>,
    theme: RefCell<String>,
    auto_indent: Cell<bool>,
    indent_guides: Cell<bool>,
    language: RefCell<String>,
    theme_css: gtk::CssProvider,
    paned: gtk::Paned,
    strings: Rc<I18n>,
    actions: BTreeMap<&'static str, gio::SimpleAction>,
    #[cfg(test)]
    file_choices: RefCell<std::collections::VecDeque<(bool, Option<PathBuf>)>>,
}
pub fn build(application: &gtk::Application) {
    create(application);
}
fn create(application: &gtk::Application) -> Rc<Editor> {
    let first = sessions::editors(application).is_empty();
    // Loads GtkSourceView's native CSS and translations, including the
    // completion popover's sizing rules. GTK is initialized by this point.
    sourceview5::init();
    crate::app_icon::register();
    // A display provider is shared by every editor on this GTK thread.
    thread_local! {
        static THEME_STYLE: gtk::CssProvider = {
            let base = gtk::CssProvider::new();
            base.load_from_string(include_str!("style.css"));
            let theme = gtk::CssProvider::new();
            if let Some(display) = gtk::gdk::Display::default() {
                gtk::style_context_add_provider_for_display(&display,&base,gtk::STYLE_PROVIDER_PRIORITY_APPLICATION);
                gtk::style_context_add_provider_for_display(&display,&theme,gtk::STYLE_PROVIDER_PRIORITY_APPLICATION + 2);
            }
            theme
        };
    }
    let strings = Rc::new(I18n::default());
    let window = gtk::ApplicationWindow::builder()
        .application(application)
        .title("Leditor")
        .default_width(1100)
        .default_height(720)
        .build();
    let root = gtk::Box::new(gtk::Orientation::Vertical, 0);
    let (model, actions, recent_menu) = menu::build(&window, &strings);
    for shortcut in SHORTCUTS {
        application
            .set_accels_for_action(&format!("win.{}", shortcut.action), shortcut.accelerators);
    }
    let menubar = gtk::PopoverMenuBar::from_model(Some(&model));
    let zoom_input = gtk::SpinButton::with_range(5.0, 800.0, 5.0);
    zoom_input.set_value(100.0);
    let spaces_input = gtk::SpinButton::with_range(1.0, 8.0, 1.0);
    spaces_input.set_value(4.0);
    for (name, input) in [("zoom", &zoom_input), ("number-spaces", &spaces_input)] {
        input.set_numeric(true);
        input.set_update_policy(gtk::SpinButtonUpdatePolicy::IfValid);
        let row = gtk::Box::new(gtk::Orientation::Horizontal, 12);
        row.set_margin_start(12);
        row.set_margin_end(12);
        row.append(&gtk::Label::new(Some(&strings.text(name))));
        row.append(input);
        menubar.add_child(&row, name);
    }
    root.append(&menubar);
    let toolbar = gtk::Box::new(gtk::Orientation::Horizontal, 0);
    toolbar.add_css_class("main-toolbar");
    let view_button = gtk::Button::from_icon_name("view-reveal-symbolic");
    if let Some(icon) = view_button.child().and_downcast::<gtk::Image>() {
        icon.set_pixel_size(24);
    }
    view_button.add_css_class("flat");
    view_button.set_action_name(Some("win.only-view"));
    toolbar.append(&view_button);
    let live_icon = gtk::Image::new();
    live_icon.set_pixel_size(24);
    let live_button = gtk::Button::builder()
        .child(&live_icon)
        .action_name("win.md-live")
        .tooltip_text(strings.text("md-live"))
        .build();
    live_button.add_css_class("flat");
    toolbar.append(&live_button);
    let terminal_button = gtk::ToggleButton::builder()
        .icon_name("utilities-terminal-symbolic")
        .build();
    terminal_button.add_css_class("flat");
    terminal_button.set_action_name(Some("win.terminal-show"));
    terminal_button.set_tooltip_text(Some(&strings.text("terminal-show")));
    toolbar.append(&terminal_button);
    root.append(&toolbar);
    let explorer = Explorer::new();
    let editor_area = gtk::Box::new(gtk::Orientation::Vertical, 0);
    let tab_bar = gtk::Box::new(gtk::Orientation::Horizontal, 0);
    tab_bar.add_css_class("tab-bar");
    let tabs_box = gtk::Box::new(gtk::Orientation::Horizontal, 0);
    let tab_scroll = gtk::ScrolledWindow::builder()
        .hscrollbar_policy(gtk::PolicyType::Automatic)
        .vscrollbar_policy(gtk::PolicyType::Never)
        .propagate_natural_width(true)
        .child(&tabs_box)
        .build();
    let plus = gtk::Button::with_label("+");
    plus.add_css_class("flat");
    plus.set_tooltip_text(Some(&strings.text("new-file")));
    tab_bar.append(&explorer.reveal);
    tab_bar.append(&tab_scroll);
    tab_bar.append(&plus);
    editor_area.append(&tab_bar);
    let stack = gtk::Stack::builder().hexpand(true).vexpand(true).build();
    stack.add_css_class("editor-surface");
    editor_area.append(&stack);
    let paned = gtk::Paned::new(gtk::Orientation::Horizontal);
    paned.set_start_child(Some(&explorer.panel));
    let terminal = terminal_panel::Panel::new(&editor_area);
    paned.set_end_child(Some(&terminal.split));
    paned.set_resize_start_child(false);
    paned.set_shrink_start_child(false);
    paned.set_position(250);
    root.append(&paned);
    let footer = gtk::CenterBox::new();
    footer.add_css_class("footer");
    let footer_left = gtk::Label::new(None);
    let footer_right = gtk::Label::new(None);
    let footer_pending = gtk::Label::new(Some(&format!("! {}", strings.text("unsaved"))));
    footer_pending.add_css_class("pending");
    let footer_spinner = gtk::Spinner::new();
    footer_spinner.set_tooltip_text(Some(&strings.text("saving")));
    let status = gtk::Box::new(gtk::Orientation::Horizontal, 6);
    status.append(&footer_spinner);
    status.append(&footer_pending);
    footer.set_start_widget(Some(&footer_left));
    footer.set_center_widget(Some(&status));
    footer.set_end_widget(Some(&footer_right));
    let search = search::SearchBar::new(&strings);
    editor_area.append(&search.bar);
    let goto = goto::GoToBar::new(&strings);
    editor_area.append(&goto.bar);
    root.append(&footer);
    let notice = gtk::Label::new(None);
    notice.set_wrap(true);
    notice.set_visible(false);
    notice.set_selectable(true);
    root.append(&notice);
    window.set_child(Some(&root));
    let editor = Rc::new(Editor {
        session_id: RefCell::new(None),
        previous_settings: RefCell::new(None),
        recent_menu,
        terminal,
        live: Cell::new(false),
        live_icon,
        only_view: Cell::new(false),
        internet_disabled: Cell::new(false),
        toolbar,
        view_button,
        input_method: crate::input_method::InputMethod::new(),
        search,
        goto,
        bracket_matching: Cell::new(true),
        whitespace: Cell::new(false),
        auto_close: Cell::new(false),
        trim_trailing: Cell::new(false),
        syntax_enabled: Cell::new(true),
        minimap: Cell::new(false),
        focus_mode: Cell::new(false),
        focus_snapshot: RefCell::new(None),
        menubar,
        footer,
        system_dark: Cell::new(false),
        applying_theme: Cell::new(false),
        #[cfg(target_os = "linux")]
        portal: RefCell::new(None),
        footer_left,
        footer_right,
        footer_pending,
        footer_spinner,
        saving: RefCell::new(std::collections::BTreeSet::new()),
        theme: RefCell::new("system".into()),
        auto_indent: Cell::new(true),
        indent_guides: Cell::new(false),
        language: RefCell::new(strings.language().to_owned()),
        theme_css: THEME_STYLE.with(Clone::clone),
        paned,
        window,
        explorer,
        stack,
        tab_bar,
        tabs_box,
        plus,
        tabs: RefCell::new(Vec::new()),
        active: Cell::new(None),
        next_id: Cell::new(1),
        busy: Cell::new(false),
        wrap: Cell::new(false),
        line_numbers: Cell::new(true),
        autosave: Cell::new(false),
        restore: Cell::new(false),
        convert: Cell::new(false),
        spaces: Cell::new(4),
        zoom: Cell::new(100.0),
        zoom_snap: Cell::new(None),
        pending: Cell::new(None),
        autosave_failed: RefCell::new(std::collections::BTreeSet::new()),
        notice,
        zoom_input,
        spaces_input,
        strings,
        actions,
        #[cfg(test)]
        file_choices: RefCell::new(std::collections::VecDeque::new()),
    });
    sessions::register(&editor);
    for (&name, action) in &editor.actions {
        let weak = Rc::downgrade(&editor);
        action.connect_activate(move |action, value| {
            if let Some(editor) = weak.upgrade() {
                if editor.busy.get() {
                    return;
                }
                if name == "session-open" {
                    if let Some(id) = value.and_then(|v| v.str()) {
                        editor.request(Intent::Session(sessions::Command::Open(Some(
                            id.to_owned(),
                        ))));
                    }
                    return;
                }
                if name == "input-method" {
                    if let Some(value) = value
                        .and_then(|v| v.str())
                        .filter(|v| ["default", "simple"].contains(v))
                    {
                        editor.input_method.set_simple(value == "simple");
                        for tab in editor.tabs.borrow().iter() {
                            editor.input_method.apply_to(&tab.view);
                        }
                        action.set_state(&value.to_variant());
                        editor.save_settings();
                    }
                    return;
                }
                if name == "syntax-language" {
                    if let Some(id) = value.and_then(|v| v.str()) {
                        editor.choose_syntax(id);
                    }
                    return;
                }
                if name == "theme" {
                    if let Some(value) = value
                        .and_then(|v| v.str())
                        .filter(|v| ["system", "light", "dark"].contains(v))
                    {
                        let windows = editor.windows();
                        for e in &windows {
                            e.theme.replace(value.into());
                        }
                        for e in windows {
                            e.apply_theme();
                        }
                        editor.save_settings();
                    }
                    return;
                }
                editor.activate(name, action);
            }
        });
    }
    let weak = Rc::downgrade(&editor);
    editor.plus.connect_clicked(move |_| {
        if let Some(editor) = weak.upgrade() {
            editor.request(Intent::New);
        }
    });
    // The window owns the controller until destruction. Other callbacks are weak.
    let owner = editor.clone();
    let handler = editor.window.connect_close_request(move |_| {
        owner.request(Intent::Quit);
        glib::Propagation::Stop
    });
    let handler = RefCell::new(Some(handler));
    editor.window.connect_destroy(move |window| {
        if let Some(handler) = handler.borrow_mut().take() {
            window.disconnect(handler);
        }
    });
    editor.setup_terminal();
    editor.setup_table_picker();
    editor.setup_search();
    editor.setup_goto();
    editor.setup_focus(&root);
    editor.setup_explorer();
    editor.setup_preferences();
    let explorer_visible = editor.explorer.panel.is_visible();
    if first {
        editor.restore_startup();
    }
    editor.update_recent();
    editor.explorer.panel.set_visible(explorer_visible);
    editor.explorer.reveal.set_visible(!explorer_visible);
    editor.actions["show-explorer"].set_state(&explorer_visible.to_variant());
    editor.save_settings();
    if editor.tabs.borrow().is_empty() {
        editor.add_tab(Document::default());
    }
    editor.refresh();
    editor.setup_theme();
    editor.apply_theme();
    editor.window.present();
    editor.refresh();
    editor
}
impl Editor {
    fn tab(&self, id: u64) -> Option<Rc<Tab>> {
        self.tabs.borrow().iter().find(|tab| tab.id == id).cloned()
    }
    fn current(&self) -> Option<Rc<Tab>> {
        self.active.get().and_then(|id| self.tab(id))
    }
    fn activate(self: &Rc<Self>, name: &str, action: &gio::SimpleAction) {
        if self.busy.get() {
            return;
        }
        match name {
            "new-window" => {
                if let Some(app) = self.window.application() {
                    create(&app);
                }
            }
            "session-save" | "session-save-as" => self.request(Intent::Session(
                sessions::Command::Save(name == "session-save-as"),
            )),
            "session-close" => self.request(Intent::Session(sessions::Command::Open(None))),
            "session-manage" => self.request(Intent::Session(sessions::Command::Manage)),
            "md-live" => {
                self.live.set(!self.live.get());
                self.presentation_changed();
            }
            name if name.starts_with("md-") => self.markdown_format(name, 2, 2),
            "only-view" => self.toggle_only_view(),
            "disable-internet" => {
                self.internet_disabled.set(!self.internet_disabled.get());
                self.actions["disable-internet"]
                    .set_state(&self.internet_disabled.get().to_variant());
                self.refresh();
                self.save_settings();
            }
            "terminal-new" => self.terminal_new(),
            "terminal-close" => self.terminal_close(),
            "terminal-show" => self.terminal_toggle(),
            "rename-active" => {
                if self.pointer_over_explorer() {
                    let path = self.explorer.selected.borrow().clone();
                    if let Some(path) = path {
                        self.operation(Operation::Rename(path));
                    }
                } else if let Some(tab) = self.current() {
                    self.operation(Operation::RenameTab(tab.id));
                }
            }
            "next-tab" => self.cycle_tab(1),
            "previous-tab" => self.cycle_tab(-1),
            "find-replace" => {
                if self.search.bar.is_visible() {
                    self.close_search();
                } else {
                    self.open_search();
                }
            }
            "go-to-line" => {
                if self.goto.bar.is_visible() {
                    self.close_goto();
                } else {
                    self.open_goto();
                }
            }
            "bracket-matching" | "whitespace" | "auto-close" | "trim-trailing" => {
                let setting = match name {
                    "bracket-matching" => &self.bracket_matching,
                    "whitespace" => &self.whitespace,
                    "auto-close" => &self.auto_close,
                    _ => &self.trim_trailing,
                };
                setting.set(!setting.get());
                action.set_state(&setting.get().to_variant());
                self.apply_text_options();
                self.save_settings();
            }
            "sort-lines" | "sort-characters" => {
                action.set_state(&true.to_variant());
                self.sort_selection(name == "sort-lines");
                action.set_state(&false.to_variant());
            }
            "focus" => self.toggle_focus(),
            "minimap" => {
                self.minimap.set(!self.minimap.get());
                action.set_state(&self.minimap.get().to_variant());
                for tab in self.tabs.borrow().iter() {
                    tab.minimap
                        .set_visible(self.minimap.get() && tab.is_text() && !tab.is_preview());
                }
                self.save_settings();
            }
            "auto-indent" | "indent-guides" => {
                let setting = if name == "auto-indent" {
                    &self.auto_indent
                } else {
                    &self.indent_guides
                };
                setting.set(!setting.get());
                action.set_state(&setting.get().to_variant());
                self.apply_text_options();
                self.save_settings();
            }
            "language" => self.language_dialog(),
            "case-first" | "case-words" | "case-upper" | "case-lower" | "insert-above"
            | "insert-below" => self.edit_transform(name),
            "enable-autosave" => {
                self.autosave.set(!self.autosave.get());
                self.autosave_failed.borrow_mut().clear();
                action.set_state(&self.autosave.get().to_variant());
                if !self.autosave.get() {
                    self.restore.set(false);
                    self.actions["restore-session"].set_state(&false.to_variant());
                }
                self.sync_restore_options();
                self.save_settings();
                self.refresh();
            }
            "restore-session" => {
                self.restore.set(self.autosave.get() && !self.restore.get());
                action.set_state(&self.restore.get().to_variant());
                self.sync_restore_options();
                self.save_settings();
                self.refresh();
            }
            "convert-tabs" => {
                self.convert.set(!self.convert.get());
                action.set_state(&self.convert.get().to_variant());
                self.apply_text_options();
            }
            "zoom-in" => self.set_zoom(self.zoom.get() + 5.0),
            "zoom-out" => self.set_zoom(self.zoom.get() - 5.0),
            "zoom-reset" => self.set_zoom(100.0),
            "open-folder" => self.operation(Operation::OpenFolder),
            "close-folder" => self.operation(Operation::CloseFolder),
            "new-folder" => self.operation(Operation::NewRootFolder),
            "show-explorer" => self.toggle_explorer(),
            "cut" | "copy" | "paste" => self.edit_clipboard(name, self.explorer.focused.get()),
            "new" => self.request(Intent::New),
            "open" => self.request(Intent::Open),
            "close" => {
                if let Some(id) = self.active.get() {
                    self.request(Intent::Close(id));
                }
            }
            "syntax-enable" => {
                self.syntax_enabled.set(!self.syntax_enabled.get());
                action.set_state(&self.syntax_enabled.get().to_variant());
                for tab in self.tabs.borrow().iter() {
                    if self.syntax_enabled.get() && !tab.syntax_detected.get() {
                        self.detect_syntax(tab);
                    }
                    self.apply_syntax(tab);
                }
                self.save_settings();
                self.refresh();
            }
            "syntax-detect" => {
                if let Some(tab) = self.current() {
                    self.detect_syntax(&tab);
                    self.refresh();
                }
            }
            "save-all" => self.request(Intent::SaveAll),
            "save" => {
                if let Some(id) = self.active.get() {
                    self.request(Intent::Save(id));
                }
            }
            "save-as" => {
                if let Some(id) = self.active.get() {
                    self.request(Intent::SaveAs(id));
                }
            }
            "undo" | "redo" => {
                if let Some(tab) = self
                    .current()
                    .filter(|t| t.is_text() && t.view.is_editable())
                {
                    let buffer = tab.source_buffer();
                    if name == "undo" && buffer.can_undo() {
                        buffer.undo();
                    }
                    if name == "redo" && buffer.can_redo() {
                        buffer.redo();
                    }
                    self.refresh();
                }
            }
            "word-wrap" => {
                let enabled = !self.wrap.get();
                self.wrap.set(enabled);
                action.set_state(&enabled.to_variant());
                for tab in self.tabs.borrow().iter() {
                    tab.set_wrap(enabled);
                }
            }
            "line-numbers" => {
                let enabled = !self.line_numbers.get();
                self.line_numbers.set(enabled);
                action.set_state(&enabled.to_variant());
                for tab in self.tabs.borrow().iter() {
                    tab.view.set_line_numbers(enabled);
                }
            }
            "keyboard" => {
                popups::keyboard(&self.window, &self.strings);
            }
            "about" => {
                popups::about(&self.window, &self.strings);
            }
            _ => {}
        }
    }
    fn select(&self, id: u64) {
        if let Some(tab) = self.tab(id) {
            self.explorer.focused.set(false);
            self.active.set(Some(id));
            self.stack.set_visible_child_name(&id.to_string());
            self.refresh();
            self.refresh_search();
            if tab.is_text() && !tab.is_preview() {
                tab.view.grab_focus();
            } else {
                self.close_search();
                self.close_goto();
                if tab.is_preview() {
                    tab.preview_scroll.grab_focus();
                } else {
                    tab.scroll.grab_focus();
                }
            }
        }
    }
    fn add_tab(self: &Rc<Self>, document: Document) -> u64 {
        let id = self.next_id.get();
        self.next_id.set(id + 1);
        let tab = Tab::new(id, document, &self.strings);
        tab.view
            .configure(self.spaces.get(), self.convert.get(), self.zoom.get());
        tab.view
            .set_indentation_options(self.auto_indent.get(), self.indent_guides.get());
        tab.view
            .set_editing_options(self.auto_close.get(), self.whitespace.get());
        self.input_method.apply_to(&tab.view);
        let scroll = gtk::EventControllerScroll::new(gtk::EventControllerScrollFlags::VERTICAL);
        scroll.set_propagation_phase(gtk::PropagationPhase::Capture);
        let weak = Rc::downgrade(self);
        scroll.connect_scroll(move |controller, _, dy| {
            if controller
                .current_event_state()
                .contains(gtk::gdk::ModifierType::CONTROL_MASK)
            {
                if let Some(e) = weak.upgrade() {
                    e.scroll_zoom(dy);
                }
                return glib::Propagation::Stop;
            }
            glib::Propagation::Proceed
        });
        tab.content.add_controller(scroll);
        self.setup_markdown_input(&tab);
        for adjustment in [tab.scroll.hadjustment(), tab.scroll.vadjustment()] {
            let weak = Rc::downgrade(&tab);
            adjustment.connect_changed(move |_| {
                if let Some(tab) = weak.upgrade() {
                    tab.live_state.layout(&tab);
                }
            });
        }
        tab.set_wrap(self.wrap.get());
        tab.view
            .set_line_numbers(self.line_numbers.get() && !self.focus_mode.get());
        tab.minimap.set_visible(self.minimap.get());
        let weak = Rc::downgrade(self);
        tab.select.connect_clicked(move |_| {
            if let Some(editor) = weak.upgrade() {
                if !editor.busy.get() {
                    editor.select(id);
                }
            }
        });
        let weak = Rc::downgrade(self);
        tab.close.connect_clicked(move |_| {
            if let Some(editor) = weak.upgrade() {
                editor.request(Intent::Close(id));
            }
        });
        let weak = Rc::downgrade(self);
        tab.view.buffer().connect_changed(move |_| {
            if let Some(editor) = weak.upgrade() {
                if let Some(tab) = editor.tab(id) {
                    tab.synchronize();
                    tab.live_state.schedule(&tab, &editor.strings);
                    if editor.active.get() == Some(id) {
                        editor.refresh_search();
                    }
                }
                editor.refresh();
            }
        });
        for property in ["can-undo", "can-redo"] {
            let weak = Rc::downgrade(self);
            tab.view
                .buffer()
                .connect_notify_local(Some(property), move |_, _| {
                    if let Some(editor) = weak.upgrade() {
                        editor.refresh();
                    }
                });
        }
        let weak = Rc::downgrade(self);
        tab.view.buffer().connect_mark_set(move |_, _, mark| {
            if let Some(e) = weak.upgrade() {
                e.update_footer();
                if matches!(mark.name().as_deref(), Some("insert" | "selection_bound")) {
                    if let Some(t) = e.tab(id) {
                        t.live_state.schedule(&t, &e.strings);
                    }
                }
                e.search_cursor_changed();
                e.refresh_sort_actions();
            }
        });
        self.setup_tab_actions(&tab);
        if self.syntax_enabled.get() {
            self.detect_syntax(&tab);
        }
        self.apply_syntax(&tab);
        self.tabs_box.append(&tab.header);
        self.stack.add_named(&tab.content, Some(&id.to_string()));
        self.tabs.borrow_mut().push(tab);
        self.select(id);
        id
    }
    fn remove_tab(self: &Rc<Self>, id: u64) {
        let mut tabs = self.tabs.borrow_mut();
        let Some(index) = tabs.iter().position(|tab| tab.id == id) else {
            return;
        };
        let tab = tabs.remove(index);
        let next = tabs.get(index).or_else(|| tabs.last()).map(|tab| tab.id);
        drop(tabs);
        self.tabs_box.remove(&tab.header);
        self.stack.remove(&tab.content);
        if self.active.get() == Some(id) {
            self.active.set(None);
            if let Some(id) = next {
                self.select(id);
            } else {
                self.add_tab(Document::default());
            }
        }
        self.refresh();
    }
    fn refresh(&self) {
        self.refresh_read_only();
        self.refresh_goto();
        self.update_footer();
        self.sync_syntax_action();
        self.pending.set(Some(std::time::Instant::now()));
        let current = self.current();
        let title = current
            .as_ref()
            .map(|tab| {
                let doc = tab.document.borrow();
                format!(
                    "{}{} — Leditor",
                    if doc.is_dirty() { "*" } else { "" },
                    doc.path
                        .as_ref()
                        .map(|p| p.display().to_string())
                        .unwrap_or_else(|| self.strings.text("untitled"))
                )
            })
            .unwrap_or_else(|| "Leditor".to_owned());
        self.window.set_title(Some(&title));
        for (&name, action) in &self.actions {
            let enabled = match name {
                name if name.starts_with("md-") => {
                    current.as_ref().is_some_and(|t| {
                        t.is_text()
                            && crate::markdown::is_markdown(t.document.borrow().path.as_deref())
                    }) && (name == "md-live" || !self.only_view.get())
                }
                "insert-above" if self.search.bar.is_visible() => false,
                "line-numbers" | "show-explorer" if self.focus_mode.get() => false,
                "session-close" => self.session_id.borrow().is_some(),
                "restore-session" => self.autosave.get(),
                "close" => current.is_some(),
                "terminal-close" => self.terminal.book.is_visible(),
                "next-tab" | "previous-tab" => self.tabs.borrow().len() > 1,
                "cut" | "copy" | "paste" if self.explorer.focused.get() => {
                    self.explorer.selected.borrow().is_some()
                }
                "save-all" => self.tabs.borrow().iter().any(|t| t.is_text()),
                "syntax-detect" | "syntax-language" => {
                    self.syntax_enabled.get() && current.as_ref().is_some_and(|t| t.is_text())
                }
                "go-to-line" | "find-replace" => current
                    .as_ref()
                    .is_some_and(|t| t.is_text() && !t.is_preview()),
                "insert-above" | "insert-below" | "case-first" | "case-words" | "case-upper"
                | "case-lower" | "cut" | "paste" => {
                    !self.only_view.get() && current.as_ref().is_some_and(|t| t.is_text())
                }
                "save" | "save-as" | "copy" => current.as_ref().is_some_and(|t| t.is_text()),
                "undo" => current.as_ref().is_some_and(|tab| {
                    !self.only_view.get() && tab.is_text() && tab.view.buffer().can_undo()
                }),
                "redo" => current.as_ref().is_some_and(|tab| {
                    !self.only_view.get() && tab.is_text() && tab.view.buffer().can_redo()
                }),
                _ => true,
            };
            action.set_enabled(!self.busy.get() && enabled);
        }
        self.refresh_sort_actions();
        self.goto.go.set_sensitive(!self.busy.get());
        self.tab_bar.set_sensitive(!self.busy.get());
        self.search.replace.set_sensitive(
            !self.busy.get()
                && !self.only_view.get()
                && current.as_ref().is_some_and(|t| t.is_text()),
        );
        self.search.replace_all.set_sensitive(
            !self.busy.get()
                && !self.only_view.get()
                && current.as_ref().is_some_and(|t| t.is_text()),
        );
        for button in self.explorer.creators.borrow().iter() {
            button.set_sensitive(!self.busy.get() && self.explorer.root.borrow().is_some());
        }
        for tab in self.tabs.borrow().iter() {
            tab.refresh(&self.strings);
            tab.view
                .set_editable(!self.busy.get() && !self.only_view.get() && tab.is_text());
            if self.active.get() == Some(tab.id) {
                tab.header.add_css_class("active");
            } else {
                tab.header.remove_css_class("active");
            }
        }
    }
    fn request(self: &Rc<Self>, intent: Intent) {
        if self.busy.replace(true) {
            return;
        }
        self.refresh();
        let focus_editor = !matches!(&intent, Intent::Operation(op) if !matches!(op, Operation::Open(_) | Operation::Duplicate(_)));
        let editor = self.clone();
        glib::spawn_future_local(async move {
            editor.run(intent).await;
            editor.busy.set(false);
            editor.refresh();
            if focus_editor {
                if let Some(tab) = editor.current() {
                    if tab.is_preview() {
                        tab.preview_scroll.grab_focus();
                    } else {
                        tab.view.grab_focus();
                    }
                }
            }
        });
    }
    async fn run(self: &Rc<Self>, intent: Intent) {
        let save_as = matches!(intent, Intent::SaveAs(_));
        match intent {
            Intent::Session(command) => {
                if let Err(e) = self.session_command(command).await {
                    self.error(&e.to_string()).await;
                }
            }
            Intent::Operation(operation) => self.run_operation(operation).await,
            Intent::New => {
                self.add_tab(Document::default());
            }
            Intent::Open => match self.select_file(false, None, None).await {
                Ok(file) => {
                    if let Some(path) = file.path() {
                        self.open_path(&path).await;
                    } else {
                        self.error(&self.strings.text("local-only")).await;
                    }
                }
                Err(error) => self.dialog_error(error).await,
            },
            Intent::Close(id) => {
                if let Some(tab) = self.tab(id) {
                    if self.confirm_close(&tab).await {
                        self.remove_tab(id);
                    }
                }
            }
            Intent::Save(id) | Intent::SaveAs(id) => {
                if let Some(tab) = self.tab(id) {
                    self.save(&tab, save_as).await;
                }
            }
            Intent::SaveAll => {
                let tabs = self.tabs.borrow().clone();
                for tab in tabs.into_iter().filter(|t| t.is_text()) {
                    if !self.save(&tab, false).await {
                        break;
                    }
                }
            }
            Intent::Quit => {
                if self.terminal.busy()
                    && self
                        .confirm_terminal()
                        .choose_future(Some(&self.window))
                        .await
                        != Ok(1)
                {
                    return;
                }
                if self.restore.get() && self.is_last_window() {
                    // Flush pending named-file edits before saving the final session.
                    // Untitled documents and write failures remain in recovery data.
                    if let Err(error) = self.save_recovery() {
                        self.error(&error.to_string()).await;
                        return;
                    }
                    let tabs = self.tabs.borrow().clone();
                    for tab in tabs {
                        let mut doc = tab.document.borrow().clone();
                        if doc.path.is_some()
                            && doc.is_dirty()
                            && tab.is_text()
                            && !self.autosave_failed.borrow().contains(&tab.id)
                        {
                            match gio::spawn_blocking(move || {
                                doc.autosave()?;
                                Ok::<_, std::io::Error>(doc)
                            })
                            .await
                            {
                                Ok(Ok(saved)) => {
                                    tab.document.borrow_mut().accept_saved_snapshot(&saved)
                                }
                                Ok(Err(error)) => self.show_background_error(&error.to_string()),
                                Err(_) => self.show_background_error("Autosave worker failed"),
                            }
                        }
                    }
                    if self.restore.get() && self.is_last_window() {
                        match self.final_recovery() {
                            Ok(()) => {
                                self.window.destroy();
                                return;
                            }
                            Err(error) => {
                                self.error(&error.to_string()).await;
                                return;
                            }
                        }
                    }
                }
                // Do not remove any tabs until every warning has been accepted.
                // A later Cancel therefore keeps even earlier discarded tabs open.
                let tabs = self.tabs.borrow().clone();
                for tab in tabs {
                    if !self.confirm_close(&tab).await {
                        return;
                    }
                }
                if self.restore.get() && self.is_last_window() {
                    if let Err(e) = self.final_recovery() {
                        self.error(&e.to_string()).await;
                        return;
                    }
                }
                self.window.destroy();
            }
        }
    }
    fn open_tab(&self, path: &std::path::Path, excluding: Option<u64>) -> Option<u64> {
        self.tabs
            .borrow()
            .iter()
            .find(|tab| {
                Some(tab.id) != excluding
                    && tab
                        .document
                        .borrow()
                        .path
                        .as_ref()
                        .is_some_and(|p| same_path(p, path))
            })
            .map(|tab| tab.id)
    }
    async fn confirm_close(self: &Rc<Self>, tab: &Tab) -> bool {
        if !tab.document.borrow().is_dirty() {
            return true;
        }
        self.select(tab.id);
        let mut args = FluentArgs::new();
        args.set("name", tab.name(&self.strings));
        let buttons = [
            self.strings.text("cancel"),
            self.strings.text("dont-save"),
            self.strings.text("save"),
        ];
        let dialog = gtk::AlertDialog::builder()
            .message(self.strings.text("unsaved"))
            .detail(self.strings.format("unsaved-detail", Some(&args)))
            .modal(true)
            .buttons(buttons.iter().map(String::as_str).collect::<Vec<_>>())
            .cancel_button(0)
            .default_button(2)
            .build();
        match dialog.choose_future(Some(&self.window)).await {
            Ok(1) => true,
            Ok(2) => self.save(tab, false).await,
            _ => false,
        }
    }
    async fn save(self: &Rc<Self>, tab: &Tab, save_as: bool) -> bool {
        if !tab.is_text() {
            return false;
        }
        let current = tab.document.borrow().path.clone();
        let path = match current.clone().filter(|_| !save_as) {
            Some(path) => path,
            None => match self
                .select_file(true, current.as_deref(), Some(&tab.name(&self.strings)))
                .await
            {
                Ok(file) => match file.path() {
                    Some(path) => path,
                    None => {
                        self.error(&self.strings.text("local-only")).await;
                        return false;
                    }
                },
                Err(error) => {
                    self.dialog_error(error).await;
                    return false;
                }
            },
        };
        let shared = self
            .windows()
            .iter()
            .any(|e| e.window != self.window && e.open_tab(&path, None).is_some());
        let same_file = current.as_ref().is_some_and(|p| same_path(p, &path));
        if self.open_tab(&path, Some(tab.id)).is_some() || (shared && !same_file) {
            self.error(&self.strings.text("destination-open")).await;
            return false;
        }
        self.saving.borrow_mut().insert(tab.id);
        self.update_footer();
        self.trim_for_save(tab, false);
        let mut snapshot = tab.document.borrow().clone();
        let result = gio::spawn_blocking(move || {
            if shared {
                snapshot.autosave()?;
            } else {
                snapshot.save_to(&path)?;
            }
            Ok::<_, std::io::Error>(snapshot)
        })
        .await;
        self.saving.borrow_mut().remove(&tab.id);
        let result = match result {
            Ok(Ok(saved)) => {
                let renamed = tab.document.borrow().path != saved.path;
                *tab.document.borrow_mut() = saved;
                if renamed && self.syntax_enabled.get() {
                    self.detect_syntax(tab);
                }
                Ok(())
            }
            Ok(Err(e)) => Err(e),
            Err(_) => Err(std::io::Error::other("Save worker failed")),
        };
        self.update_footer();
        match result {
            Ok(()) => {
                self.autosave_failed.borrow_mut().remove(&tab.id);
                if self.autosave_failed.borrow().is_empty() {
                    self.notice.set_visible(false);
                }
                self.refresh_explorer();
                self.refresh();
                true
            }
            Err(error) => {
                self.error(&error.to_string()).await;
                false
            }
        }
    }
    /// The OS selector is a boundary: controller tests supply its result instead
    /// of relying on translated buttons or widgets in another portal process.
    #[cfg(not(test))]
    async fn select_file(
        &self,
        save: bool,
        current: Option<&std::path::Path>,
        suggested_name: Option<&str>,
    ) -> Result<gio::File, glib::Error> {
        let dialog = gtk::FileDialog::builder()
            .title(
                self.strings
                    .text(if save { "save-as" } else { "open-file" }),
            )
            .modal(true)
            .build();
        if save {
            if let Some(path) = current {
                dialog.set_initial_file(Some(&gio::File::for_path(path)));
            } else {
                dialog.set_initial_name(Some(suggested_name.unwrap_or("Untitled.txt")));
            }
            dialog.save_future(Some(&self.window)).await
        } else {
            dialog.open_future(Some(&self.window)).await
        }
    }

    #[cfg(test)]
    async fn select_file(
        &self,
        save: bool,
        _current: Option<&std::path::Path>,
        _suggested_name: Option<&str>,
    ) -> Result<gio::File, glib::Error> {
        let (expected_save, path) = self
            .file_choices
            .borrow_mut()
            .pop_front()
            .expect("test must queue a response for the file selector");
        assert_eq!(save, expected_save, "unexpected file selector operation");
        path.map(gio::File::for_path).ok_or_else(|| {
            glib::Error::new(
                gtk::DialogError::Dismissed,
                "File selection cancelled by test",
            )
        })
    }

    async fn dialog_error(&self, error: glib::Error) {
        if !error.matches(gtk::DialogError::Dismissed)
            && !error.matches(gtk::DialogError::Cancelled)
        {
            self.error(&error.to_string()).await;
        }
    }
    async fn error(&self, reason: &str) {
        let mut args = FluentArgs::new();
        args.set("reason", reason);
        let dialog = gtk::AlertDialog::builder()
            .message(self.strings.text("error-title"))
            .detail(self.strings.format("error-detail", Some(&args)))
            .buttons([self.strings.text("close").as_str()])
            .cancel_button(0)
            .modal(true)
            .build();
        let _ = dialog.choose_future(Some(&self.window)).await;
    }
}

#[cfg(all(test, target_os = "linux"))]
#[path = "ui_tests.rs"]
mod tests;
