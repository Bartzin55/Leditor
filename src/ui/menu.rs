use super::*;

pub(super) fn build(
    window: &gtk::ApplicationWindow,
    strings: &I18n,
) -> (
    gio::Menu,
    BTreeMap<&'static str, gio::SimpleAction>,
    gio::Menu,
) {
    let model = gio::Menu::new();
    let recent = gio::Menu::new();
    let mut actions = BTreeMap::new();
    for (menu_name, entries) in [
        (
            "file",
            vec![
                "new",
                "new-window",
                "open",
                "close",
                "new-folder",
                "open-folder",
                "close-folder",
                "save",
                "save-as",
                "save-all",
            ],
        ),
        (
            "edit",
            vec![
                "copy",
                "cut",
                "paste",
                "undo",
                "redo",
                "find-replace",
                "auto-close",
                "trim-trailing",
                "sort-lines",
                "sort-characters",
                "auto-indent",
                "convert-tabs",
                "number-spaces",
                "insert-above",
                "insert-below",
                "case-first",
                "case-words",
                "case-upper",
                "case-lower",
            ],
        ),
        (
            "view",
            vec![
                "only-view",
                "bracket-matching",
                "whitespace",
                "go-to-line",
                "word-wrap",
                "indent-guides",
                "zoom",
                "zoom-in",
                "zoom-out",
                "zoom-reset",
                "syntax-enable",
                "syntax-detect",
                "syntax-language",
            ],
        ),
        ("markdown", vec![]),
        (
            "window",
            vec!["minimap", "focus", "line-numbers", "show-explorer", "theme"],
        ),
        (
            "sessions",
            vec![
                "session-save",
                "session-save-as",
                "session-close",
                "session-recent",
                "session-manage",
            ],
        ),
        (
            "terminal",
            vec!["terminal-new", "terminal-close", "terminal-show"],
        ),
        (
            "other",
            vec![
                "input-method",
                "disable-internet",
                "enable-autosave",
                "restore-session",
                "keyboard",
                "language",
                "about",
            ],
        ),
    ] {
        let submenu = gio::Menu::new();
        let cases = gio::Menu::new();
        let indentation = gio::Menu::new();
        let syntax = gio::Menu::new();
        if menu_name == "markdown" {
            let live = gio::SimpleAction::new_stateful("md-live", None, &false.to_variant());
            window.add_action(&live);
            actions.insert("md-live", live);
            submenu.append(Some(&strings.text("md-live")), Some("win.md-live"));
            for (title, names) in [
                (
                    "md-headers",
                    vec!["md-h1", "md-h2", "md-h3", "md-h4", "md-h5", "md-h6"],
                ),
                (
                    "md-emphasis",
                    vec![
                        "md-bold",
                        "md-italic",
                        "md-strike",
                        "md-highlight",
                        "md-code",
                        "md-fence",
                    ],
                ),
                ("md-lists", vec!["md-ul", "md-ol", "md-task"]),
                ("other", vec!["md-rule", "md-table"]),
            ] {
                let group = gio::Menu::new();
                for name in names {
                    let action = gio::SimpleAction::new(name, None);
                    window.add_action(&action);
                    actions.insert(name, action);
                    if name == "md-table" {
                        let model = gio::Menu::new();
                        let item = gio::MenuItem::new(None, None);
                        item.set_attribute_value("custom", Some(&"md-table-grid".to_variant()));
                        model.append_item(&item);
                        group.append_submenu(Some(&strings.text(name)), &model);
                    } else {
                        group.append(Some(&strings.text(name)), Some(&format!("win.{name}")));
                    }
                }
                submenu.append_submenu(Some(&strings.text(title)), &group);
            }
        }
        for name in entries {
            if name == "session-recent" {
                submenu.append_submenu(Some(&strings.text(name)), &recent);
                continue;
            }
            let action = match name {
                "theme" | "syntax-language" | "input-method" => gio::SimpleAction::new_stateful(
                    name,
                    Some(glib::VariantTy::STRING),
                    &match name {
                        "theme" => "system",
                        "input-method" => "default",
                        _ => "plain",
                    }
                    .to_variant(),
                ),
                "minimap" | "focus" | "indent-guides" | "word-wrap" | "convert-tabs"
                | "enable-autosave" | "restore-session" | "whitespace" | "go-to-line"
                | "auto-close" | "trim-trailing" | "sort-lines" | "sort-characters"
                | "terminal-show" | "only-view" | "disable-internet" => {
                    gio::SimpleAction::new_stateful(name, None, &false.to_variant())
                }
                "auto-indent" | "line-numbers" | "show-explorer" | "syntax-enable"
                | "bracket-matching" => {
                    gio::SimpleAction::new_stateful(name, None, &true.to_variant())
                }
                _ => gio::SimpleAction::new(name, None),
            };
            window.add_action(&action);
            actions.insert(name, action);
            let label = match name {
                "new" => "new-file",
                "open" => "open-file",
                "close" => "close-file",
                "line-numbers" => "line-counter",
                "keyboard" => "keyboard-shortcuts",
                _ => name,
            };
            let target = match name {
                "auto-indent" | "convert-tabs" | "number-spaces" => &indentation,
                "case-first" | "case-words" | "case-upper" | "case-lower" => &cases,
                "syntax-enable" | "syntax-detect" | "syntax-language" => &syntax,
                _ => &submenu,
            };
            if name == "input-method" {
                let methods = gio::Menu::new();
                for (value, label) in [("default", "input-default"), ("simple", "input-simple")] {
                    methods.append(
                        Some(&strings.text(label)),
                        Some(&format!("win.input-method::{value}")),
                    );
                }
                submenu.append_submenu(Some(&strings.text("input-method")), &methods);
            } else if name == "theme" {
                let themes = gio::Menu::new();
                for (value, label) in [
                    ("system", "system-theme"),
                    ("light", "light-theme"),
                    ("dark", "dark-theme"),
                ] {
                    themes.append(
                        Some(&strings.text(label)),
                        Some(&format!("win.theme::{value}")),
                    );
                }
                submenu.append_submenu(Some(&strings.text("theme")), &themes);
            } else if name == "syntax-language" {
                let languages = gio::Menu::new();
                languages.append(
                    Some(&strings.text("plain-text")),
                    Some("win.syntax-language::plain"),
                );
                let manager = sourceview5::LanguageManager::default();
                let mut items: Vec<_> = manager
                    .language_ids()
                    .iter()
                    .filter_map(|id| manager.language(id))
                    .collect();
                items.sort_by_key(|l| l.name().to_lowercase());
                for language in items {
                    let item = gio::MenuItem::new(Some(&language.name()), None);
                    item.set_action_and_target_value(
                        Some("win.syntax-language"),
                        Some(&language.id().to_variant()),
                    );
                    languages.append_item(&item);
                }
                syntax.append_section(None, &languages);
            } else if name == "zoom" || name == "number-spaces" {
                let item = gio::MenuItem::new(None, None);
                item.set_attribute_value("custom", Some(&name.to_variant()));
                target.append_item(&item);
            } else {
                target.append(Some(&strings.text(label)), Some(&format!("win.{name}")));
            }
            if name == "number-spaces" {
                submenu.append_submenu(Some(&strings.text("indentation-options")), &indentation);
            }
        }
        if menu_name == "edit" {
            submenu.append_submenu(Some(&strings.text("convert-case")), &cases);
        }
        if menu_name == "view" {
            submenu.append_submenu(Some(&strings.text("syntax-highlighting")), &syntax);
        }
        model.append_submenu(Some(&strings.text(menu_name)), &submenu);
    }
    // Navigation actions have shortcuts without adding new menu entries.
    for name in ["next-tab", "previous-tab", "rename-active"] {
        let action = gio::SimpleAction::new(name, None);
        window.add_action(&action);
        actions.insert(name, action);
    }
    let action = gio::SimpleAction::new("session-open", Some(glib::VariantTy::STRING));
    window.add_action(&action);
    actions.insert("session-open", action);
    (model, actions, recent)
}
