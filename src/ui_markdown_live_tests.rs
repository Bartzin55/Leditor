use super::*;

#[test]
#[ignore = "Uses a graphical X11 display and xdotool"]
fn edit_and_render_in_place() {
    if crate::test_support::in_child_process(module_path!(), "edit_and_render_in_place") {
        return;
    }
    let temp = tempfile::tempdir().unwrap();
    std::env::set_var("XDG_DATA_HOME", temp.path());
    std::env::set_var("XDG_CONFIG_HOME", temp.path());
    gtk::init().unwrap();
    let app = gtk::Application::builder()
        .application_id("io.github.leditor.LiveTest")
        .flags(gio::ApplicationFlags::NON_UNIQUE)
        .build();
    app.register(gio::Cancellable::NONE).unwrap();
    let e = create(&app);
    let plain = e.current().unwrap();
    assert!(!e.actions["md-table"].is_enabled());
    let path = temp.path().join("exemplo.md");
    let src = "# Título\n\n**café** e ==ótimo==\n\n| A | B |\n|-|-|\n| 1 | 2 |\n\nÚltima linha\n";
    std::fs::write(&path, src).unwrap();
    let t = e.tab(e.add_tab(Document::open(&path).unwrap())).unwrap();
    let b = t.view.buffer();
    let source = || b.text(&b.start_iter(), &b.end_iter(), true).to_string();
    let visible = || b.text(&b.start_iter(), &b.end_iter(), false).to_string();
    b.place_cursor(&b.end_iter());
    t.view.grab_focus();
    drain();
    let key = |keys: &str| {
        assert!(std::process::Command::new("xdotool")
            .args(["key", "--clearmodifiers", keys])
            .status()
            .unwrap()
            .success());
        drain();
    };
    key("ctrl+m");
    assert!(e.live.get());
    pump_until(|| visible().starts_with("Título\n\ncafé e ótimo"));
    assert_eq!(source(), src);
    assert!(!t.document.borrow().is_dirty());
    assert!(t.view.is_editable() && !t.is_preview());
    assert!(labels(t.view.upcast_ref()).iter().any(|v| v == "B"));
    capture(&e, "112-live.png");
    // Click the table as displayed in the source view, then type in its source.
    fn table_label(w: &gtk::Widget) -> Option<gtk::Label> {
        if let Some(label) = w.downcast_ref::<gtk::Label>().filter(|l| l.text() == "B") {
            return Some(label.clone());
        }
        let mut child = w.first_child();
        while let Some(c) = child {
            if let Some(label) = table_label(&c) {
                return Some(label);
            }
            child = c.next_sibling();
        }
        None
    }
    drain();
    let bounds = table_label(t.view.upcast_ref())
        .unwrap()
        .compute_bounds(&e.window)
        .unwrap();
    let active_window = std::process::Command::new("xdotool")
        .arg("getactivewindow")
        .output()
        .unwrap();
    let id = String::from_utf8(active_window.stdout).unwrap();
    assert!(std::process::Command::new("xdotool")
        .args([
            "mousemove",
            "--window",
            id.trim(),
            &(bounds.x() as i32 + 5).to_string(),
            &(bounds.y() as i32 + 5).to_string(),
            "click",
            "1"
        ])
        .status()
        .unwrap()
        .success());
    pump_until(|| !labels(t.view.upcast_ref()).iter().any(|v| v == "B"));
    assert!(visible().contains("| A | B |"));
    b.place_cursor(&b.end_iter());
    append(&t, "\n***ação*** com `código` e ~~riscado~~\n");
    b.place_cursor(&b.start_iter());
    pump_until(|| visible().contains("ação com código e riscado"));
    key("ctrl+s");
    pump_until(|| std::fs::read_to_string(&path).is_ok_and(|text| text == source()));
    b.undo();
    assert_eq!(source(), src);
    key("ctrl+s");
    pump_until(|| !t.document.borrow().is_dirty());
    b.place_cursor(&b.end_iter());
    key("ctrl+l");
    assert!(t.is_preview() && !t.view.is_editable());
    assert!(!e.actions["md-bold"].is_enabled());
    key("ctrl+m");
    assert!(!t.is_preview() && !t.view.is_editable());
    assert_eq!(visible(), src);
    key("ctrl+l");
    assert!(t.view.is_editable());
    assert_eq!(source(), src);
    assert!(!t.document.borrow().is_dirty());
    let word = b.iter_at_line_offset(8, 2).unwrap();
    b.place_cursor(&word);
    key("ctrl+b");
    key("ctrl+i");
    assert!(source().contains("***Última*** linha"), "{}", source());
    b.undo();
    assert!(source().contains("**Última** linha"));
    b.undo();
    assert_eq!(source(), src);
    b.place_cursor(&b.end_iter());
    toggle(&e, "md-bold");
    assert!(source().ends_with("****"));
    assert_eq!(b.cursor_position(), b.char_count() - 2);
    b.undo();
    b.place_cursor(&b.iter_at_line(8).unwrap());
    key("ctrl+shift+e");
    assert!(source().ends_with("Última linha\n```\n\n```\n"));
    b.undo();
    b.place_cursor(&b.iter_at_line(8).unwrap());
    key("ctrl+shift+t");
    let h = e.strings.text("md-cell-head");
    let txt = e.strings.text("md-cell-text");
    assert!(source().ends_with(&format!("Última linha\n\n{h} | {h}\n-|-\n{txt} | {txt}\n")));
    b.undo();
    key("ctrl+q");
    assert!(source().contains("\n- [ ] \n- [ ] \n- [ ] "));
    b.undo();
    b.place_cursor(&b.iter_at_line(0).unwrap());
    key("ctrl+3");
    assert!(source().starts_with("\n### Título\n\n"));
    b.undo();
    assert_eq!(source(), src);
    for (key_name, delim) in [("ctrl+h", "=="), ("ctrl+u", "~~"), ("ctrl+e", "``")] {
        b.select_range(
            &b.iter_at_line_offset(8, 6).unwrap(),
            &b.iter_at_line(8).unwrap(),
        );
        key(key_name);
        assert!(
            source().contains(&format!("{delim}Última{delim} linha")),
            "{key_name}: {}",
            source()
        );
        b.undo();
    }
    b.place_cursor(&b.end_iter());
    key("ctrl+shift+minus");
    assert!(source().ends_with("\n\n---\n"), "{}", source());
    b.undo();
    let explorer = e.explorer.panel.is_visible();
    key("ctrl+d");
    assert_ne!(explorer, e.explorer.panel.is_visible());
    // The custom menu grid must be mounted, including the tenth column and row.
    fn grid_cell(w: &gtk::Widget) -> Option<gtk::Button> {
        if w.tooltip_text().as_deref() == Some("10 × 10") {
            return w.clone().downcast().ok();
        }
        let mut child = w.first_child();
        while let Some(c) = child {
            if let Some(button) = grid_cell(&c) {
                return Some(button);
            }
            child = c.next_sibling();
        }
        None
    }
    grid_cell(e.menubar.upcast_ref())
        .expect("attached table picker")
        .emit_clicked();
    assert_eq!(source().matches(&*h).count(), 10);
    assert_eq!(source().matches(&*txt).count(), 90);
    b.undo();
    assert_eq!(source(), src);
    e.select(plain.id);
    assert!(!e.actions["md-live"].is_enabled());
    e.window.destroy();
}
