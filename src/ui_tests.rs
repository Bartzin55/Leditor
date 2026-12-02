use super::*;
use crate::session;
use sourceview5::prelude::ViewExt;
use std::time::{Duration, Instant};

#[path = "ui_170_tests.rs"]
mod version170;

#[track_caller]
fn pump_until(mut condition: impl FnMut() -> bool) {
    let caller = std::panic::Location::caller();
    let deadline = Instant::now() + Duration::from_secs(8);
    let context = glib::MainContext::default();
    while !condition() {
        assert!(Instant::now() < deadline, "GTK timed out at {caller}");
        for _ in 0..100 {
            if !context.pending() {
                break;
            }
            context.iteration(false);
        }
        std::thread::sleep(Duration::from_millis(10));
    }
}
fn drain() {
    let until = Instant::now() + Duration::from_millis(100);
    pump_until(|| Instant::now() >= until);
}
fn labels(widget: &gtk::Widget) -> Vec<String> {
    let mut result = Vec::new();
    if let Some(label) = widget.downcast_ref::<gtk::Label>() {
        result.push(label.text().to_string());
    }
    let mut child = widget.first_child();
    while let Some(widget) = child {
        result.extend(labels(&widget));
        child = widget.next_sibling();
    }
    result
}
fn button(widget: &gtk::Widget, label: &str) -> Option<gtk::Button> {
    if let Some(button) = widget.downcast_ref::<gtk::Button>() {
        if button
            .label()
            .is_some_and(|text| text.replace('_', "") == label)
        {
            return Some(button.clone());
        }
    }
    let mut child = widget.first_child();
    while let Some(widget) = child {
        if let Some(found) = button(&widget, label) {
            return Some(found);
        }
        child = widget.next_sibling();
    }
    None
}
#[track_caller]
fn click(label: &str) {
    let mut found = None;
    pump_until(|| {
        let context = glib::MainContext::default();
        for _ in 0..100 {
            if !context.pending() {
                break;
            }
            context.iteration(false);
        }
        found = gtk::Window::list_toplevels()
            .iter()
            .filter(|w| w.is_visible())
            .find_map(|w| button(w, label));
        found.is_some()
    });
    found.unwrap().emit_clicked();
}
fn run(editor: &Rc<Editor>, intent: Intent) {
    editor.request(intent);
    pump_until(|| !editor.busy.get());
}
fn append(tab: &Tab, text: &str) {
    let buffer = tab.view.buffer();
    buffer.begin_user_action();
    buffer.insert(&mut buffer.end_iter(), text);
    buffer.end_user_action();
}
fn queue(editor: &Editor, save: bool, path: Option<&std::path::Path>) {
    editor
        .file_choices
        .borrow_mut()
        .push_back((save, path.map(ToOwned::to_owned)));
}
fn toggle(editor: &Rc<Editor>, name: &str) {
    editor.actions[name].activate(None);
}

/// The editor, warnings and popups are real GTK widgets. Only OS file choices
/// are scripted, so this test does not depend on a portal or translated controls.
#[test]
fn tabs_history_layout_dialogs_and_file_safety() {
    if crate::test_support::in_child_process(
        module_path!(),
        "tabs_history_layout_dialogs_and_file_safety",
    ) {
        return;
    }
    let test_home = tempfile::tempdir().unwrap();
    std::env::set_var("XDG_DATA_HOME", test_home.path());
    std::env::set_var("XDG_CONFIG_HOME", test_home.path());
    std::env::set_var("GSETTINGS_BACKEND", "memory");
    glib::set_prgname(Some("leditor-tests"));
    glib::set_application_name("Leditor tests");
    gtk::init().unwrap();
    let application = gtk::Application::builder()
        .application_id("io.github.leditor.Test")
        .build();
    application.register(None::<&gio::Cancellable>).unwrap();
    let editor = create(&application);
    assert_eq!(editor.tabs.borrow().len(), 1);
    let a = editor.current().unwrap();
    assert_eq!(
        editor.stack.visible_child_name().as_deref(),
        Some(a.id.to_string().as_str())
    );
    assert!(a.document.borrow().text.is_empty());
    assert!(a.view.is_editable());
    assert!(editor.actions["save"].is_enabled());
    assert!(!editor.actions["undo"].is_enabled());
    append(&a, "first");
    editor.plus.emit_clicked();
    pump_until(|| !editor.busy.get());
    let b = editor.current().unwrap();
    append(&b, "second");
    assert_ne!(a.id, b.id);
    assert_eq!(a.name(&editor.strings), "Untitled");
    assert_eq!(b.name(&editor.strings), "Untitled");
    assert_eq!(editor.tabs.borrow().len(), 2);
    assert_eq!(a.document.borrow().text, "first");
    assert_eq!(b.document.borrow().text, "second");
    assert_eq!(b.dirty.opacity(), 1.0);
    toggle(&editor, "undo");
    assert_eq!(b.document.borrow().text, "");
    assert_eq!(b.dirty.opacity(), 0.0);
    assert_eq!(a.document.borrow().text, "first");
    editor.select(a.id);
    toggle(&editor, "undo");
    assert_eq!(a.document.borrow().text, "");
    toggle(&editor, "redo");
    assert_eq!(a.document.borrow().text, "first");
    editor.select(b.id);
    toggle(&editor, "redo");
    assert_eq!(b.document.borrow().text, "second");
    // Closing a background tab must act on its ID, not the active index.
    a.close.emit_clicked();
    click("Cancel");
    pump_until(|| !editor.busy.get());
    assert!(editor.tab(a.id).is_some());
    assert_eq!(editor.active.get(), Some(a.id));
    queue(&editor, true, None);
    editor.request(Intent::Close(a.id));
    click("Save");
    pump_until(|| !editor.busy.get());
    assert_eq!(a.document.borrow().text, "first");
    assert!(editor.tab(a.id).is_some());
    editor.request(Intent::Close(a.id));
    click("Don't save");
    pump_until(|| !editor.busy.get());
    assert!(editor.tab(a.id).is_none());
    assert_eq!(b.document.borrow().text, "second");
    let path = test_home.path().join("document.txt");
    queue(&editor, true, Some(&path));
    run(&editor, Intent::Save(b.id));
    assert_eq!(std::fs::read_to_string(&path).unwrap(), "second");
    assert_eq!(b.name(&editor.strings), "document.txt");
    assert_eq!(b.dirty.opacity(), 0.0);
    // Undo across a save must still compare against the saved snapshot.
    toggle(&editor, "undo");
    assert!(b.document.borrow().is_dirty());
    toggle(&editor, "redo");
    assert!(!b.document.borrow().is_dirty());
    let copy = test_home.path().join("copy.txt");
    append(&b, " copy");
    queue(&editor, true, Some(&copy));
    run(&editor, Intent::SaveAs(b.id));
    assert_eq!(std::fs::read_to_string(&path).unwrap(), "second");
    assert_eq!(std::fs::read_to_string(&copy).unwrap(), "second copy");
    queue(&editor, false, Some(&path));
    run(&editor, Intent::Open);
    let c = editor.current().unwrap();
    assert_ne!(c.id, b.id);
    append(&c, " unsaved");
    editor.select(b.id);
    queue(
        &editor,
        false,
        Some(&test_home.path().join("./document.txt")),
    );
    run(&editor, Intent::Open);
    assert_eq!(editor.active.get(), Some(c.id));
    assert_eq!(editor.tabs.borrow().len(), 2);
    assert_eq!(c.document.borrow().text, "second unsaved");
    #[cfg(unix)]
    {
        let link = test_home.path().join("alias.txt");
        std::os::unix::fs::symlink(&path, &link).unwrap();
        queue(&editor, false, Some(&link));
        run(&editor, Intent::Open);
        assert_eq!(editor.active.get(), Some(c.id));
        assert_eq!(editor.tabs.borrow().len(), 2);
    }
    // Saving another tab over an open destination is rejected without data loss.
    queue(&editor, true, Some(&path));
    editor.request(Intent::SaveAs(b.id));
    click("Close");
    pump_until(|| !editor.busy.get());
    assert_eq!(b.document.borrow().path.as_deref(), Some(copy.as_path()));
    assert_eq!(std::fs::read_to_string(&path).unwrap(), "second");
    // Open failures leave all existing buffers and the active tab intact.
    let invalid = test_home.path().join("invalid.bin");
    std::fs::write(&invalid, [0xff]).unwrap();
    queue(&editor, false, Some(&invalid));
    run(&editor, Intent::Open);
    let unsupported = editor.current().unwrap();
    assert!(unsupported.unsupported.get());
    assert!(unsupported.title.has_css_class("unsupported-title"));
    assert!(labels(unsupported.scroll.upcast_ref()).contains(&"Unsupported file".into()));
    assert!(!editor.actions["save"].is_enabled());
    capture(&editor, "unsupported.png");
    run(&editor, Intent::Close(unsupported.id));
    assert_eq!(editor.tabs.borrow().len(), 2);
    assert_eq!(c.document.borrow().text, "second unsaved");
    queue(&editor, false, None);
    run(&editor, Intent::Open);
    assert_eq!(editor.active.get(), Some(c.id));
    // Actual layout must wrap within one logical line, and hide horizontal scroll.
    drain();
    assert!(c.scroll.hadjustment().upper() <= c.scroll.hadjustment().page_size() + 1.0);
    append(&c, &format!(" {}\nline two\n\n", "longword".repeat(140)));
    pump_until(|| c.view.width() > 200);
    drain();
    let logical_lines = c.view.buffer().line_count();
    assert_eq!(logical_lines, 4);
    pump_until(|| c.scroll.hadjustment().upper() > c.scroll.hadjustment().page_size());
    let before = c.view.line_yrange(&c.view.buffer().start_iter()).1;
    toggle(&editor, "word-wrap");
    drain();
    assert_eq!(c.view.wrap_mode(), gtk::WrapMode::WordChar);
    assert_eq!(b.view.wrap_mode(), gtk::WrapMode::WordChar);
    assert_eq!(c.scroll.hscrollbar_policy(), gtk::PolicyType::Never);
    assert_eq!(c.view.buffer().line_count(), logical_lines);
    let after = c.view.line_yrange(&c.view.buffer().start_iter()).1;
    assert!(after > before);
    assert!(
        c.view
            .line_yrange(&c.view.buffer().iter_at_line(1).unwrap())
            .0
            >= after
    );
    toggle(&editor, "line-numbers");
    assert!(!c.view.shows_line_numbers());
    assert!(!b.view.shows_line_numbers());
    toggle(&editor, "line-numbers");
    assert!(c.view.shows_line_numbers());
    toggle(&editor, "word-wrap");
    assert_eq!(c.scroll.hscrollbar_policy(), gtk::PolicyType::Automatic);
    assert!(
        !b.document.borrow().is_dirty(),
        "view changes must not dirty a saved document"
    );
    // New tabs inherit current view settings and have no undo history.
    toggle(&editor, "word-wrap");
    toggle(&editor, "line-numbers");
    run(&editor, Intent::New);
    let d = editor.current().unwrap();
    assert_eq!(d.view.wrap_mode(), gtk::WrapMode::WordChar);
    assert!(!d.view.shows_line_numbers());
    assert!(!d.view.buffer().can_undo());
    run(&editor, Intent::Close(d.id));
    // Popups share the package version and shortcut definitions with the app.
    let about = popups::about(&editor.window, &editor.strings);
    let icon = about
        .child()
        .unwrap()
        .first_child()
        .unwrap()
        .downcast::<gtk::Image>()
        .unwrap();
    assert!(icon.paintable().is_some());
    let contents = labels(about.upcast_ref());
    assert!(contents.contains(&env!("CARGO_PKG_VERSION").to_owned()));
    assert!(contents.contains(&popups::RELEASE_DATE.to_owned()));
    assert!(!contents.iter().any(|s| s.contains("github.com")));
    click("OK");
    drain();
    let keyboard = popups::keyboard(&editor.window, &editor.strings);
    let contents = labels(keyboard.upcast_ref());
    for shortcut in SHORTCUTS {
        assert!(contents.contains(&shortcut.display.to_owned()));
        assert!(!application
            .accels_for_action(&format!("win.{}", shortcut.action))
            .is_empty());
    }
    click("Close");
    drain();
    // Failed save during close keeps that exact tab and its contents open.
    let old_path = c.document.borrow().path.clone();
    c.document.borrow_mut().path = Some(test_home.path().join("missing/file.txt"));
    editor.request(Intent::Close(c.id));
    click("Save");
    click("Close");
    pump_until(|| !editor.busy.get());
    assert!(editor.tab(c.id).is_some());
    assert!(c.document.borrow().is_dirty());
    c.document.borrow_mut().path = old_path;
    append(&b, " last change");
    // Cancel at the second quit warning must not remove the first tab either.
    editor.request(Intent::Quit);
    click("Don't save");
    click("Cancel");
    pump_until(|| !editor.busy.get());
    assert!(editor.window.is_visible());
    assert_eq!(editor.tabs.borrow().len(), 2);
    assert!(b.document.borrow().is_dirty());
    // Closing the final tab replaces it only after the warning is accepted.
    editor.request(Intent::Close(b.id));
    click("Don't save");
    pump_until(|| !editor.busy.get());
    editor.request(Intent::Close(c.id));
    click("Cancel");
    pump_until(|| !editor.busy.get());
    assert_eq!(editor.tabs.borrow().len(), 1);
    assert_eq!(editor.active.get(), Some(c.id));
    editor.request(Intent::Close(c.id));
    click("Don't save");
    pump_until(|| !editor.busy.get());
    assert_eq!(editor.tabs.borrow().len(), 1);
    let replacement = editor.current().unwrap();
    assert_ne!(replacement.id, c.id);
    assert_eq!(replacement.name(&editor.strings), "Untitled");
    assert!(replacement.document.borrow().text.is_empty());
    assert!(!replacement.document.borrow().is_dirty());
    assert!(!replacement.view.buffer().can_undo());
    // A clean final tab is replaced too; the X and menu share this close path.
    replacement.close.emit_clicked();
    pump_until(|| !editor.busy.get());
    assert_eq!(editor.tabs.borrow().len(), 1);
    let e = editor.current().unwrap();
    assert_ne!(e.id, replacement.id);
    assert!(e.document.borrow().text.is_empty());
    assert!(e.id > d.id);
    version_one_features(&editor, test_home.path());
    editor.select(e.id);
    append(&e, "quit save");
    let current_path = editor.current().unwrap().document.borrow().path.clone();
    let quit_path = current_path
        .clone()
        .unwrap_or_else(|| test_home.path().join("quit.txt"));
    if current_path.is_none() {
        queue(&editor, true, Some(&quit_path));
    }
    editor.request(Intent::Quit);
    click("Save");
    pump_until(|| !editor.busy.get());
    assert!(!editor.window.is_visible());
    assert_eq!(std::fs::read_to_string(quit_path).unwrap(), "quit save");
    assert!(editor.file_choices.borrow().is_empty());
    version_one_one_features(&application, test_home.path());
    version_one_two_features(&application);
}

fn version_one_features(editor: &Rc<Editor>, root: &std::path::Path) {
    let original = editor.current().unwrap();
    editor.load_folder(root.to_owned());
    assert!(labels(editor.explorer.rows.upcast_ref())
        .iter()
        .any(|s| s == "document.txt"));
    toggle(editor, "show-explorer");
    assert!(!editor.explorer.panel.is_visible());
    assert!(editor.explorer.reveal.is_visible());
    toggle(editor, "show-explorer");
    assert!(editor.explorer.panel.is_visible());
    editor.operation(Operation::Create(root.to_owned(), true));
    answer_name("created-folder");
    pump_until(|| !editor.busy.get());
    assert!(root.join("created-folder").is_dir());
    editor.operation(Operation::Create(root.join("created-folder"), false));
    answer_name("created.txt");
    pump_until(|| !editor.busy.get());
    let created = editor.current().unwrap();
    assert!(root.join("created-folder/created.txt").exists());
    editor.select(original.id);
    let row = explorer_row(editor, &root.join("created-folder/created.txt"));
    row.clone()
        .downcast::<gtk::Button>()
        .unwrap()
        .emit_clicked();
    assert!(row.has_css_class("selected"));
    assert_eq!(editor.active.get(), Some(original.id));
    editor.explorer.pointer_inside.set(true);
    toggle(editor, "rename-active");
    editor.explorer.pointer_inside.set(false);
    answer_name("renamed.txt");
    pump_until(|| !editor.busy.get());
    assert!(root.join("created-folder/renamed.txt").exists());
    assert_eq!(created.name(&editor.strings), "renamed.txt");
    assert_eq!(editor.active.get(), Some(original.id));
    run(editor, Intent::Close(created.id));
    queue(editor, true, Some(&root.join("Draft.txt")));
    editor.operation(Operation::RenameTab(original.id));
    pump_until(|| !editor.busy.get());
    assert_eq!(original.name(&editor.strings), "Draft.txt");
    assert_eq!(
        original.document.borrow().path.as_deref(),
        Some(root.join("Draft.txt").as_path())
    );
    let folder = root.join("tree");
    std::fs::create_dir(&folder).unwrap();
    let nested = folder.join("nested");
    std::fs::create_dir(&nested).unwrap();
    let path = nested.join("file.txt");
    std::fs::write(&path, "alpha\nbeta\n").unwrap();
    run(editor, Intent::Operation(Operation::Open(path.clone())));
    let text = editor.current().unwrap();
    editor
        .explorer
        .expanded
        .borrow_mut()
        .extend([folder.clone(), nested.clone()]);
    editor.refresh_explorer();
    capture(editor, "explorer.png");
    editor.operation(Operation::CopyPath(path.clone()));
    let copied = glib::MainContext::default()
        .block_on(editor.window.clipboard().read_text_future())
        .unwrap()
        .unwrap();
    assert_eq!(copied.as_str(), path.to_string_lossy());
    editor.operation(Operation::CopyRelativePath(path.clone()));
    let copied = glib::MainContext::default()
        .block_on(editor.window.clipboard().read_text_future())
        .unwrap()
        .unwrap();
    assert_eq!(copied.as_str(), "/tree/nested/file.txt");
    let buffer = text.view.buffer();
    buffer.place_cursor(&buffer.start_iter());
    // Native context action, keyboard signal and Edit menu share line semantics.
    text.view.activate_action("clipboard.copy", None).unwrap();
    let copied = glib::MainContext::default()
        .block_on(text.view.clipboard().read_text_future())
        .unwrap()
        .unwrap();
    assert_eq!(copied, "alpha\n");
    text.view.emit_by_name::<()>("cut-clipboard", &[]);
    assert_eq!(text.document.borrow().text, "beta\n");
    toggle(editor, "undo");
    assert_eq!(text.document.borrow().text, "alpha\nbeta\n");
    buffer.select_range(&buffer.start_iter(), &buffer.iter_at_offset(2));
    toggle(editor, "cut");
    assert_eq!(text.document.borrow().text, "pha\nbeta\n");
    toggle(editor, "undo");
    buffer.place_cursor(&buffer.iter_at_offset(7));
    toggle(editor, "cut");
    assert_eq!(text.document.borrow().text, "alpha\n");
    toggle(editor, "undo");
    buffer.select_range(&buffer.start_iter(), &buffer.iter_at_offset(5));
    text.view.clipboard().set_text("Ω");
    text.view.activate_action("clipboard.paste", None).unwrap();
    pump_until(|| text.document.borrow().text == "Ω\nbeta\n");
    toggle(editor, "undo");
    assert_eq!(text.document.borrow().text, "alpha\nbeta\n");
    append(&text, "dirty");
    buffer.place_cursor(&buffer.end_iter());
    text.view.copy_or_cut(true);
    assert_eq!(text.document.borrow().text, "alpha\nbeta\n");
    toggle(editor, "undo");
    assert!(text.document.borrow().text.ends_with("dirty"));
    editor.select(original.id);
    run(editor, Intent::Operation(Operation::Duplicate(text.id)));
    let duplicate = editor.current().unwrap();
    assert_eq!(duplicate.name(&editor.strings), "Untitled.txt");
    assert!(duplicate.document.borrow().path.is_none());
    assert!(duplicate.document.borrow().is_dirty());
    assert_eq!(
        duplicate.document.borrow().text,
        text.document.borrow().text
    );
    append(&duplicate, " independent");
    assert_ne!(
        duplicate.document.borrow().text,
        text.document.borrow().text
    );
    let active = editor.active.get();
    let target = controller::<gtk::DropTarget>(&original.header);
    assert!(target.emit_by_name::<bool>(
        "drop",
        &[
            &glib::BoxedValue(
                format!("leditor-tab:{}:{}", editor.window.id(), duplicate.id).to_value()
            ),
            &0.0f64,
            &0.0f64
        ]
    ));
    assert_eq!(editor.tabs.borrow()[0].id, duplicate.id);
    assert_eq!(editor.active.get(), active);
    assert_eq!(std::fs::read_to_string(&path).unwrap(), "alpha\nbeta\n");
    let destination = root.join("destination");
    std::fs::create_dir(&destination).unwrap();
    editor.refresh_explorer();
    let destination_row = explorer_row(editor, &destination);
    let target = controller::<gtk::DropTarget>(&destination_row);
    assert!(target.emit_by_name::<bool>(
        "drop",
        &[
            &glib::BoxedValue(gio::File::for_path(&folder).to_value()),
            &0.0f64,
            &0.0f64
        ]
    ));
    pump_until(|| !editor.busy.get());
    let moved = destination.join("tree/nested/file.txt");
    assert_eq!(
        text.document.borrow().path.as_deref(),
        Some(moved.as_path())
    );
    assert!(text.document.borrow().is_dirty());
    assert!(!folder.exists());
    run(editor, Intent::Operation(Operation::Open(moved.clone())));
    assert_eq!(editor.active.get(), Some(text.id));
    run(
        editor,
        Intent::Operation(Operation::Clipboard(moved.clone(), false)),
    );
    run(editor, Intent::Operation(Operation::Paste(root.to_owned())));
    assert_eq!(
        std::fs::read_to_string(root.join("file.txt")).unwrap(),
        "alpha\nbeta\n"
    );
    // Close All cancellation retains every document, even previously accepted ones.
    let count = editor.tabs.borrow().len();
    editor.operation(Operation::CloseAll);
    click("Don't save");
    click("Cancel");
    pump_until(|| !editor.busy.get());
    assert_eq!(editor.tabs.borrow().len(), count);
    editor.operation(Operation::Delete(moved.clone()));
    click("Cancel");
    pump_until(|| !editor.busy.get());
    assert!(moved.exists());
    assert!(text.document.borrow().path.is_some());
    editor.operation(Operation::Delete(moved.clone()));
    click("Delete");
    pump_until(|| !editor.busy.get());
    assert!(!moved.exists());
    assert!(text.document.borrow().path.is_none());
    assert!(text.document.borrow().is_dirty());
    assert!(text.document.borrow().text.contains("dirty"));
    run(editor, Intent::Operation(Operation::CloseFolder));
    assert!(editor.explorer.root.borrow().is_none());
    assert_eq!(editor.tabs.borrow().len(), count);
    for id in [duplicate.id, text.id] {
        editor.request(Intent::Close(id));
        click("Don't save");
        pump_until(|| !editor.busy.get());
    }
    assert_eq!(editor.tabs.borrow().len(), 1);
}

#[allow(deprecated)]
fn answer_name(name: &str) {
    let mut dialog = None;
    pump_until(|| {
        dialog = gtk::Window::list_toplevels()
            .iter()
            .filter(|w| w.is_visible())
            .find_map(|w| w.clone().downcast::<gtk::Dialog>().ok());
        dialog.is_some()
    });
    let dialog = dialog.unwrap();
    let entry = dialog
        .content_area()
        .first_child()
        .unwrap()
        .downcast::<gtk::Entry>()
        .unwrap();
    entry.set_text(name);
    dialog.response(gtk::ResponseType::Ok);
}
fn capture(editor: &Editor, name: &str) {
    let Ok(directory) = std::env::var("LEDITOR_QA_DIR") else {
        return;
    };
    drain();
    let paintable = gtk::WidgetPaintable::new(Some(&editor.window));
    let snapshot = gtk::Snapshot::new();
    paintable.snapshot(
        &snapshot,
        f64::from(editor.window.width()),
        f64::from(editor.window.height()),
    );
    if let Some(node) = snapshot.to_node() {
        let texture = editor
            .window
            .renderer()
            .unwrap()
            .render_texture(&node, None);
        texture
            .save_to_png(std::path::Path::new(&directory).join(name))
            .unwrap();
    }
}

fn controller<T: IsA<gtk::EventController> + IsA<glib::Object> + glib::types::StaticType>(
    widget: &impl IsA<gtk::Widget>,
) -> T {
    let controllers = widget.observe_controllers();
    (0..controllers.n_items())
        .find_map(|i| controllers.item(i).unwrap().downcast::<T>().ok())
        .unwrap()
}
fn explorer_row(editor: &Editor, path: &std::path::Path) -> gtk::Widget {
    let mut child = editor.explorer.rows.first_child();
    while let Some(row) = child {
        if row.tooltip_text().as_deref() == Some(path.to_string_lossy().as_ref()) {
            return row;
        }
        child = row.next_sibling();
    }
    panic!("Missing explorer row: {}", path.display());
}

fn version_one_one_features(application: &gtk::Application, root: &std::path::Path) {
    let editor = create(application);
    assert!(!editor.autosave.get());
    assert!(!editor.actions["restore-session"].is_enabled());
    let tab = editor.current().unwrap();
    let buffer = tab.view.buffer();
    buffer.set_text("    alpha\n\tbeta\n  gamma\nend");
    buffer.select_range(&buffer.start_iter(), &buffer.iter_at_line(3).unwrap());
    tab.view.unindent_lines(
        &mut buffer.start_iter(),
        &mut buffer.iter_at_line(3).unwrap(),
    );
    assert_eq!(tab.document.borrow().text, "alpha\nbeta\ngamma\nend");
    buffer.undo();
    assert_eq!(
        tab.document.borrow().text,
        "    alpha\n\tbeta\n  gamma\nend"
    );
    buffer.redo();
    toggle(&editor, "convert-tabs");
    editor.spaces_input.set_value(2.0);
    buffer.place_cursor(&buffer.end_iter());
    tab.view
        .indent_lines(&mut buffer.iter_at_line(3).unwrap(), &mut buffer.end_iter());
    assert!(tab.document.borrow().text.ends_with("  end"));
    buffer.undo();
    assert!(tab.document.borrow().text.ends_with("end"));
    editor.set_zoom(800.0);
    assert_eq!(editor.zoom_input.value(), 800.0);
    toggle(&editor, "zoom-in");
    assert_eq!(editor.zoom.get(), 800.0);
    editor.set_zoom(5.0);
    toggle(&editor, "zoom-out");
    assert_eq!(editor.zoom.get(), 5.0);
    editor.set_zoom(98.0);
    editor.scroll_zoom(-1.0);
    assert_eq!(editor.zoom.get(), 100.0);
    editor.scroll_zoom(-1.0);
    assert_eq!(editor.zoom.get(), 100.0);
    editor.set_zoom(150.0);
    drain();
    capture(&editor, "v110-zoom-highlight.png");
    toggle(&editor, "zoom-reset");
    assert_eq!(editor.zoom.get(), 100.0);
    let path = root.join("autosave.txt");
    std::fs::write(&path, "before").unwrap();
    let id = editor.add_tab(Document::open(&path).unwrap());
    let named = editor.tab(id).unwrap();
    toggle(&editor, "enable-autosave");
    assert!(editor.actions["restore-session"].is_enabled());
    append(&named, " after");
    assert_eq!(std::fs::read_to_string(&path).unwrap(), "before");
    pump_until(|| !named.document.borrow().is_dirty() && !editor.busy.get());
    assert_eq!(std::fs::read_to_string(&path).unwrap(), "before after");
    assert!(tab.document.borrow().path.is_none());
    assert!(tab.document.borrow().is_dirty());
    std::fs::write(&path, "external edit").unwrap();
    append(&named, " local edit");
    pump_until(|| editor.autosave_failed.borrow().contains(&id));
    assert_eq!(std::fs::read_to_string(&path).unwrap(), "external edit");
    assert!(named.document.borrow().is_dirty());
    assert!(editor.notice.is_visible());
    toggle(&editor, "restore-session");
    editor.load_folder(root.to_owned());
    editor.select(tab.id);
    let expected = tab.document.borrow().text.clone();
    run(&editor, Intent::Quit);
    let restored = create(application);
    assert!(restored.restore.get());
    assert_eq!(restored.tabs.borrow().len(), 2);
    assert_eq!(restored.current().unwrap().document.borrow().text, expected);
    assert_eq!(restored.explorer.root.borrow().as_deref(), Some(root));
    let recovered = restored.tabs.borrow()[1].clone();
    assert!(recovered.document.borrow().path.is_none());
    assert!(recovered.document.borrow().text.ends_with("local edit"));
    toggle(&restored, "enable-autosave");
    assert!(!restored.restore.get());
    assert!(!restored.actions["restore-session"].is_enabled());
    restored.window.destroy();
    let _ = std::fs::remove_dir_all(crate::session::directory());
}

fn version_one_two_features(application: &gtk::Application) {
    let editor = create(application);
    let tab = editor.current().unwrap();
    let buffer = tab.view.buffer();
    buffer.set_text(" \ttext");
    buffer.place_cursor(&buffer.end_iter());
    tab.view.insert_newline();
    assert_eq!(tab.document.borrow().text, " \ttext\n \t");
    buffer.undo();
    assert_eq!(tab.document.borrow().text, " \ttext");
    buffer.redo();
    assert_eq!(tab.document.borrow().text, " \ttext\n \t");
    toggle(&editor, "auto-indent");
    tab.view.insert_newline();
    assert!(tab.document.borrow().text.ends_with("\n"));
    toggle(&editor, "auto-indent");
    toggle(&editor, "indent-guides");
    assert!(editor.indent_guides.get());
    buffer.set_text("ação\nespañol");
    buffer.place_cursor(&buffer.iter_at_offset(2));
    editor.edit_transform("case-upper");
    assert_eq!(tab.document.borrow().text, "AÇÃO\nespañol");
    buffer.undo();
    assert_eq!(tab.document.borrow().text, "ação\nespañol");
    buffer.place_cursor(&buffer.iter_at_offset(0));
    editor.edit_transform("insert-above");
    assert_eq!(tab.document.borrow().text, "\nação\nespañol");
    assert_eq!(buffer.cursor_position(), 0);
    buffer.undo();
    buffer.place_cursor(&buffer.iter_at_offset(2));
    editor.edit_transform("insert-below");
    assert_eq!(tab.document.borrow().text, "aç\não\nespañol");
    assert!(editor.footer_pending.is_visible());
    editor.saving.borrow_mut().insert(tab.id);
    editor.update_footer();
    assert!(editor.footer_spinner.is_visible());
    assert!(!editor.footer_pending.is_visible());
    editor.saving.borrow_mut().clear();
    editor.zoom_input.set_value(145.0);
    editor.spaces_input.set_value(3.0);
    editor.theme.replace("light".into());
    editor.apply_theme();
    let settings = gtk::Settings::default().unwrap();
    if settings
        .find_property("gtk-interface-color-scheme")
        .is_some()
    {
        let value = settings.property_value("gtk-interface-color-scheme");
        assert_eq!(
            glib::EnumValue::from_value(&value).unwrap().1.nick(),
            "light"
        );
    }
    if editor
        .theme_css
        .find_property("prefers-color-scheme")
        .is_some()
    {
        let value = editor.theme_css.property_value("prefers-color-scheme");
        assert_eq!(
            glib::EnumValue::from_value(&value).unwrap().1.nick(),
            "light"
        );
    }
    editor.save_settings();
    editor.window.destroy();
    let restored = create(application);
    assert_eq!(restored.zoom.get(), 145.0);
    assert_eq!(restored.spaces.get(), 3);
    assert_eq!(restored.theme.borrow().as_str(), "light");
    restored.window.destroy();
    let _ = std::fs::remove_dir_all(crate::session::directory());
}

#[test]
#[ignore = "Run separately with a graphical display and PDFium runtime"]
fn version_150_syntax_media_and_save_all() {
    if crate::test_support::in_child_process(
        module_path!(),
        "version_150_syntax_media_and_save_all",
    ) {
        return;
    }
    let temp = tempfile::tempdir().unwrap();
    std::env::set_var("XDG_CONFIG_HOME", temp.path());
    std::env::set_var("XDG_DATA_HOME", temp.path());
    std::env::set_var("GSETTINGS_BACKEND", "memory");
    let _ = std::fs::remove_dir_all(crate::session::directory());
    gtk::init().unwrap();
    let app = gtk::Application::builder()
        .application_id("io.github.leditor.V150Tests")
        .flags(gio::ApplicationFlags::NON_UNIQUE)
        .build();
    app.register(gio::Cancellable::NONE).unwrap();
    let e = create(&app);
    let initial = e.current().unwrap();
    // Menus are in the requested order, with translated labels and all languages.
    for locale in ["en-US", "pt-BR", "es"] {
        let strings = I18n::new(locale);
        let (menu, _, _) = menu::build(&gtk::ApplicationWindow::new(&app), &strings);
        assert_eq!(menu.n_items(), 8);
        for (i, name) in [
            "file", "edit", "view", "markdown", "window", "sessions", "terminal", "other",
        ]
        .iter()
        .enumerate()
        {
            assert_eq!(
                menu.item_attribute_value(i as i32, "label", None)
                    .unwrap()
                    .str()
                    .unwrap(),
                strings.text(name)
            );
        }
        let view = menu.item_link(2, "submenu").unwrap();
        let syntax = view.item_link(view.n_items() - 1, "submenu").unwrap();
        let languages = syntax.item_link(2, "section").unwrap();
        assert_eq!(
            languages.n_items() as usize,
            sourceview5::LanguageManager::default().language_ids().len() + 1
        );
        assert_eq!(
            languages
                .item_attribute_value(0, "label", None)
                .unwrap()
                .str()
                .unwrap(),
            strings.text("plain-text")
        );
    }
    let rust = temp.path().join("example.rs");
    std::fs::write(&rust, "fn main() {\n    let message = \"Olá\";\n}\n").unwrap();
    queue(&e, false, Some(&rust));
    run(&e, Intent::Open);
    let text = e.current().unwrap();
    assert_eq!(text.source_buffer().language().unwrap().id(), "rust");
    let buffer = text.source_buffer();
    buffer.ensure_highlight(&buffer.start_iter(), &buffer.end_iter());
    assert!(
        !buffer.start_iter().tags().is_empty(),
        "Rust keyword must have a syntax tag"
    );
    assert!(!text.document.borrow().is_dirty());
    assert!(!buffer.can_undo());
    e.choose_syntax("python");
    assert_eq!(
        e.actions["syntax-language"].state().unwrap().str(),
        Some("python")
    );
    e.select(initial.id);
    assert_eq!(
        e.actions["syntax-language"].state().unwrap().str(),
        Some("plain")
    );
    e.select(text.id);
    assert_eq!(
        e.actions["syntax-language"].state().unwrap().str(),
        Some("python")
    );
    e.actions["syntax-detect"].activate(None);
    assert_eq!(buffer.language().unwrap().id(), "rust");
    e.actions["syntax-enable"].activate(None);
    assert!(!buffer.is_highlight_syntax());
    assert!(!e.actions["syntax-detect"].is_enabled());
    assert!(!session::load_settings()
        .unwrap()
        .boolean("settings", "syntax")
        .unwrap());
    e.actions["syntax-enable"].activate(None);
    e.choose_syntax("plain");
    assert!(buffer.language().is_none());
    e.choose_syntax("rust");
    for theme in ["light", "dark"] {
        e.theme.replace(theme.into());
        e.apply_theme();
        assert_eq!(
            buffer.style_scheme().unwrap().id(),
            if theme == "light" {
                "leditor-light"
            } else {
                "leditor-dark"
            }
        );
    }
    append(&text, "// edit");
    buffer.undo();
    assert_eq!(
        text.document.borrow().text,
        std::fs::read_to_string(&rust).unwrap()
    );
    // Save All saves existing files, prompts for untitled, and stops at Cancel.
    append(&initial, "untitled content");
    append(&text, "// saved");
    let pending_id = e.add_tab(Document::default());
    append(&e.tab(pending_id).unwrap(), "leave dirty");
    let destination = temp.path().join("created.txt");
    queue(&e, true, Some(&destination));
    queue(&e, true, None);
    run(&e, Intent::SaveAll);
    assert_eq!(
        std::fs::read_to_string(&destination).unwrap(),
        "untitled content"
    );
    assert!(std::fs::read_to_string(&rust)
        .unwrap()
        .ends_with("// saved"));
    assert!(e.tab(pending_id).unwrap().document.borrow().is_dirty());
    queue(&e, true, Some(temp.path()));
    e.request(Intent::SaveAll);
    click("Close");
    pump_until(|| !e.busy.get());
    assert!(e.tab(pending_id).unwrap().document.borrow().is_dirty());
    assert!(e.tab(pending_id).unwrap().document.borrow().path.is_none());
    // Both image decoders, readonly commands and real zoom geometry.
    let pixbuf =
        gtk::gdk_pixbuf::Pixbuf::new(gtk::gdk_pixbuf::Colorspace::Rgb, false, 8, 320, 180).unwrap();
    pixbuf.fill(0x3070b0ff);
    for extension in ["png", "jpeg"] {
        let path = temp.path().join(format!("image.{extension}"));
        pixbuf.savev(&path, extension, &[]).unwrap();
        let original = std::fs::read(&path).unwrap();
        queue(&e, false, Some(&path));
        run(&e, Intent::Open);
        let tab = e.current().unwrap();
        assert!(tab.media.get());
        assert!(!tab.is_text());
        assert!(!tab.minimap.is_visible());
        assert!(!e.actions["save"].is_enabled());
        assert!(!e.actions["find-replace"].is_enabled());
        assert!(e.footer_left.text().is_empty());
        assert_eq!(tab.viewer.borrow().as_ref().unwrap().page_count(), 1);
        e.set_zoom(200.0);
        drain();
        let area = tab
            .viewer
            .borrow()
            .as_ref()
            .unwrap()
            .content
            .first_child()
            .unwrap()
            .downcast::<gtk::DrawingArea>()
            .unwrap();
        assert_eq!(area.content_width(), 640);
        assert_eq!(area.content_height(), 360);
        e.set_zoom(100.0);
        assert_eq!(e.footer_right.text(), "100%");
        e.edit_transform("case-upper");
        assert!(!glib::MainContext::default().block_on(e.save(&tab, false)));
        assert_eq!(std::fs::read(&path).unwrap(), original);
        let key = e.recovery_key();
        let index = e.tabs.borrow().iter().position(|t| t.id == tab.id).unwrap();
        let recovered = session::recover(&key, &format!("tab-{index}")).unwrap();
        assert!(recovered.viewer);
        assert_eq!(recovered.document.path.as_deref(), Some(path.as_path()));
    }
    let pdf = temp.path().join("two-pages.pdf");
    std::fs::write(&pdf, test_pdf()).unwrap();
    queue(&e, false, Some(&pdf));
    run(&e, Intent::Open);
    let pdf_tab = e.current().unwrap();
    let viewer = pdf_tab.viewer.borrow().as_ref().unwrap().clone();
    assert_eq!(viewer.page_count(), 2);
    pump_until(|| viewer.rendered_pages() > 0);
    pdf_tab
        .scroll
        .vadjustment()
        .set_value(pdf_tab.scroll.vadjustment().upper());
    pump_until(|| viewer.rendered_pages() == 2);
    if let Ok(directory) = std::env::var("LEDITOR_QA_DIR") {
        drain();
        let snapshot = gtk::Snapshot::new();
        gtk::WidgetPaintable::new(Some(&e.window)).snapshot(
            &snapshot,
            e.window.width() as f64,
            e.window.height() as f64,
        );
        e.window
            .renderer()
            .unwrap()
            .render_texture(snapshot.to_node().unwrap(), None)
            .save_to_png(std::path::Path::new(&directory).join("pdf.png"))
            .unwrap();
    }
    e.set_zoom(800.0);
    drain();
    assert_eq!(e.footer_right.text(), "800%");
    e.set_zoom(5.0);
    drain();
    e.set_zoom(100.0);
    let corrupt = temp.path().join("bad.pdf");
    std::fs::write(&corrupt, b"not a PDF").unwrap();
    assert!(glib::MainContext::default()
        .block_on(crate::viewer::Viewer::load(corrupt, 100.0))
        .is_err());
    let bad_image = temp.path().join("bad.png");
    std::fs::write(&bad_image, b"not a PNG").unwrap();
    assert!(glib::MainContext::default()
        .block_on(crate::viewer::Viewer::load(bad_image, 100.0))
        .is_err());
    // A snapshot restores media as media, not an empty writable text document.
    e.restore.set(true);
    e.autosave.set(true);
    e.save_settings();
    e.save_recovery().unwrap();
    e.window.destroy();
    let restored = create(&app);
    pump_until(|| {
        restored
            .tabs
            .borrow()
            .iter()
            .filter(|t| t.media.get())
            .all(|t| t.viewer.borrow().is_some())
    });
    assert_eq!(
        restored
            .tabs
            .borrow()
            .iter()
            .filter(|t| t.media.get())
            .count(),
        3
    );
    assert!(restored
        .tabs
        .borrow()
        .iter()
        .any(|t| t.document.borrow().text == "leave dirty"));
    if let Ok(directory) = std::env::var("LEDITOR_QA_DIR") {
        for theme in ["light", "dark"] {
            e.select(text.id);
            e.theme.replace(theme.into());
            e.apply_theme();
            drain();
            let snapshot = gtk::Snapshot::new();
            gtk::WidgetPaintable::new(Some(&e.window)).snapshot(
                &snapshot,
                e.window.width() as f64,
                e.window.height() as f64,
            );
            e.window
                .renderer()
                .unwrap()
                .render_texture(snapshot.to_node().unwrap(), None)
                .save_to_png(std::path::Path::new(&directory).join(format!("syntax-{theme}.png")))
                .unwrap();
        }
    }
    restored.window.destroy();
    e.window.destroy();
    drain();
}

fn test_pdf() -> Vec<u8> {
    let stream = "0.2 0.4 0.8 rg 40 40 200 120 re f\n";
    let objects = [
        "<< /Type /Catalog /Pages 2 0 R >>".to_owned(),
        "<< /Type /Pages /Kids [3 0 R 4 0 R] /Count 2 >>".to_owned(),
        "<< /Type /Page /Parent 2 0 R /MediaBox [0 0 400 500] /Resources << >> /Contents 5 0 R >>"
            .to_owned(),
        "<< /Type /Page /Parent 2 0 R /MediaBox [0 0 400 500] /Resources << >> /Contents 5 0 R >>"
            .to_owned(),
        format!("<< /Length {} >>\nstream\n{stream}endstream", stream.len()),
    ];
    let mut pdf = b"%PDF-1.4\n".to_vec();
    let mut offsets = Vec::new();
    for (i, obj) in objects.iter().enumerate() {
        offsets.push(pdf.len());
        pdf.extend_from_slice(format!("{} 0 obj\n{}\nendobj\n", i + 1, obj).as_bytes());
    }
    let xref = pdf.len();
    pdf.extend_from_slice(b"xref\n0 6\n0000000000 65535 f \n");
    for offset in offsets {
        pdf.extend_from_slice(format!("{offset:010} 00000 n \n").as_bytes());
    }
    pdf.extend_from_slice(
        format!("trailer\n<< /Size 6 /Root 1 0 R >>\nstartxref\n{xref}\n%%EOF\n").as_bytes(),
    );
    pdf
}

#[test]
#[ignore = "Run separately with a graphical display"]
fn source_engine_and_tab_navigation() {
    if crate::test_support::in_child_process(module_path!(), "source_engine_and_tab_navigation") {
        return;
    }
    use sourceview5::prelude::MapExt;
    let temp = tempfile::tempdir().unwrap();
    std::env::set_var("XDG_CONFIG_HOME", temp.path());
    std::env::set_var("XDG_DATA_HOME", temp.path());
    std::env::set_var("GSETTINGS_BACKEND", "memory");
    let _ = std::fs::remove_dir_all(session::directory());
    gtk::init().unwrap();
    let app = gtk::Application::builder()
        .application_id("io.github.leditor.EngineTest")
        .flags(gio::ApplicationFlags::NON_UNIQUE)
        .build();
    app.register(gio::Cancellable::NONE).unwrap();
    let e = create(&app);
    let first = e.current().unwrap();
    let b = first.source_buffer();
    assert!(!e.actions["next-tab"].is_enabled());
    assert_eq!(
        first.minimap.buffer(),
        b.clone().upcast::<gtk::TextBuffer>()
    );
    assert_eq!(
        first.minimap.view().unwrap(),
        first.view.clone().upcast::<sourceview5::View>()
    );
    for (mode, input, expected) in [
        ("case-upper", "ação Straße", "AÇÃO STRASSE"),
        ("case-lower", "AÇÃO ESPAÑOLA", "ação española"),
        ("case-first", "  éCOLE Straße", "  ÉCOLE Straße"),
        (
            "case-words",
            " olá-mundo API mañana",
            " Olá-Mundo API Mañana",
        ),
    ] {
        b.set_text(input);
        b.select_range(&b.start_iter(), &b.end_iter());
        e.edit_transform(mode);
        assert_eq!(first.document.borrow().text, expected);
        let (start, end) = b.selection_bounds().unwrap();
        assert_eq!(b.text(&start, &end, true), expected);
        e.actions["undo"].activate(None);
        assert_eq!(first.document.borrow().text, input);
        e.actions["redo"].activate(None);
        assert_eq!(first.document.borrow().text, expected);
    }
    e.actions["convert-tabs"].activate(None);
    for width in [2, 4, 8] {
        e.spaces_input.set_value(width as f64);
        assert_eq!(first.view.tab_width(), width);
        assert!(first.view.is_insert_spaces_instead_of_tabs());
        b.set_text("alpha\nbeta\nuntouched");
        first
            .view
            .indent_lines(&mut b.start_iter(), &mut b.iter_at_line(2).unwrap());
        assert_eq!(
            first.document.borrow().text,
            format!("{0}alpha\n{0}beta\nuntouched", " ".repeat(width as usize))
        );
        b.undo();
        assert_eq!(first.document.borrow().text, "alpha\nbeta\nuntouched");
    }
    for light in [true, false] {
        e.theme.replace(if light { "light" } else { "dark" }.into());
        e.apply_theme();
        let scheme = b.style_scheme().unwrap();
        assert_eq!(
            scheme.id(),
            if light {
                "leditor-light"
            } else {
                "leditor-dark"
            }
        );
        assert_eq!(
            scheme
                .style("current-line-number")
                .unwrap()
                .foreground()
                .as_deref(),
            Some("#ffd41f")
        );
    }
    let second = e.add_tab(Document::default());
    let third = e.add_tab(Document::default());
    e.actions["next-tab"].activate(None);
    assert_eq!(e.active.get(), Some(first.id));
    e.actions["previous-tab"].activate(None);
    assert_eq!(e.active.get(), Some(third));
    e.actions["previous-tab"].activate(None);
    assert_eq!(e.active.get(), Some(second));
    // Navigation follows the same vector used by drag reorder.
    e.tabs.borrow_mut().swap(0, 1);
    e.actions["next-tab"].activate(None);
    assert_eq!(e.active.get(), Some(first.id));
    e.open_search();
    e.search.find.grab_focus();
    e.actions["next-tab"].activate(None);
    assert_eq!(e.active.get(), Some(third));
    assert!(!first.document.borrow().text.is_empty());
    e.close_search();
    for shortcut in SHORTCUTS {
        assert!(!app
            .accels_for_action(&format!("win.{}", shortcut.action))
            .is_empty());
        assert_ne!(e.strings.text(shortcut.label), shortcut.label);
    }
    e.window.destroy();
}

#[cfg(target_os = "linux")]
#[test]
#[ignore = "Run separately under X11 with xdotool and a window manager"]
fn native_keyboard_and_map_input() {
    if crate::test_support::in_child_process(module_path!(), "native_keyboard_and_map_input") {
        return;
    }
    fn key(value: &str) {
        assert!(std::process::Command::new("xdotool")
            .args(["key", "--clearmodifiers", value])
            .status()
            .unwrap()
            .success());
        drain();
    }
    let temp = tempfile::tempdir().unwrap();
    std::env::set_var("XDG_CONFIG_HOME", temp.path());
    std::env::set_var("XDG_DATA_HOME", temp.path());
    std::env::set_var("GSETTINGS_BACKEND", "memory");
    let _ = std::fs::remove_dir_all(session::directory());
    gtk::init().unwrap();
    let app = gtk::Application::builder()
        .application_id("io.github.leditor.InputTest")
        .flags(gio::ApplicationFlags::NON_UNIQUE)
        .build();
    app.register(gio::Cancellable::NONE).unwrap();
    let e = create(&app);
    let tab = e.current().unwrap();
    let b = tab.source_buffer();
    pump_until(|| e.window.is_active());
    tab.view.grab_focus();
    b.set_text("    first  ");
    b.place_cursor(&b.iter_at_offset(7));
    key("Home");
    assert_eq!(b.cursor_position(), 4);
    key("Home");
    assert_eq!(b.cursor_position(), 0);
    key("End");
    assert_eq!(b.cursor_position(), 9);
    key("End");
    assert_eq!(b.cursor_position(), 11);
    key("shift+Home");
    assert_eq!(
        b.selection_bounds().map(|(s, e)| (s.offset(), e.offset())),
        Some((4, 11))
    );
    b.set_text("");
    e.actions["auto-close"].activate(None);
    key("parenleft");
    assert_eq!(tab.document.borrow().text, "()");
    key("parenright");
    assert_eq!(tab.document.borrow().text, "()");
    key("ctrl+z");
    assert_eq!(tab.document.borrow().text, "");
    e.actions["auto-close"].activate(None);
    key("parenleft");
    assert_eq!(tab.document.borrow().text, "(");
    key("ctrl+g");
    assert!(e.goto.bar.is_visible());
    key("ctrl+f");
    assert!(e.search.bar.is_visible());
    assert!(!e.goto.bar.is_visible());
    key("ctrl+g");
    assert!(e.goto.bar.is_visible());
    assert!(!e.search.bar.is_visible());
    key("Escape");
    assert!(!e.goto.bar.is_visible());
    e.actions["convert-tabs"].activate(None);
    b.set_text("a");
    b.place_cursor(&b.end_iter());
    key("Tab");
    assert_eq!(tab.document.borrow().text, "a   ");
    key("ctrl+z");
    assert_eq!(tab.document.borrow().text, "a");
    key("ctrl+shift+z");
    assert_eq!(tab.document.borrow().text, "a   ");
    b.set_text("one\ntwo\nthree");
    b.select_range(&b.start_iter(), &b.iter_at_line(2).unwrap());
    key("Tab");
    assert_eq!(tab.document.borrow().text, "    one\n    two\nthree");
    key("shift+Tab");
    assert_eq!(tab.document.borrow().text, "one\ntwo\nthree");
    let second = e.add_tab(Document::default());
    key("ctrl+Tab");
    assert_eq!(e.active.get(), Some(tab.id));
    key("ctrl+shift+Tab");
    assert_eq!(e.active.get(), Some(second));
    e.open_search();
    e.search.find.grab_focus();
    key("ctrl+Tab");
    assert_eq!(e.active.get(), Some(tab.id));
    e.close_search();
    e.load_folder(temp.path().to_owned());
    key("ctrl+shift+w");
    pump_until(|| !e.busy.get());
    assert!(e.explorer.root.borrow().is_none());
    // Native map input scrolls the source view and leaves document contents intact.
    b.set_text(&"fn example() {\n    let value = 42;\n    println!(\"Olá\");\n}\n".repeat(100));
    e.choose_syntax("rust");
    b.place_cursor(&b.start_iter());
    tab.view
        .scroll_to_iter(&mut b.start_iter(), 0.0, true, 0.0, 0.0);
    e.actions["minimap"].activate(None);
    drain();
    let map_width = tab.minimap.width();
    for (theme, name) in [
        ("dark", "153-native-dark.png"),
        ("light", "153-native-light.png"),
    ] {
        e.theme.replace(theme.into());
        e.apply_theme();
        capture(&e, name);
    }
    e.set_zoom(150.0);
    drain();
    assert_eq!(tab.minimap.width(), map_width);
    let point = tab
        .minimap
        .compute_point(&e.window, &gtk::graphene::Point::new(35.0, 160.0))
        .unwrap();
    let id = std::process::Command::new("xdotool")
        .arg("getactivewindow")
        .output()
        .unwrap();
    let id = String::from_utf8(id.stdout).unwrap();
    assert!(std::process::Command::new("xdotool")
        .args([
            "mousemove",
            "--window",
            id.trim(),
            &(point.x() as i32).to_string(),
            &(point.y() as i32).to_string(),
            "click",
            "1"
        ])
        .status()
        .unwrap()
        .success());
    pump_until(|| tab.scroll.vadjustment().value() > 0.0);
    assert_eq!(
        tab.document.borrow().text,
        "fn example() {\n    let value = 42;\n    println!(\"Olá\");\n}\n".repeat(100)
    );
    e.window.destroy();
}

#[test]
#[ignore = "Run separately with a graphical display to keep GTK on one test thread"]
fn version_160_editing_and_navigation() {
    if crate::test_support::in_child_process(module_path!(), "version_160_editing_and_navigation") {
        return;
    }
    let temp = tempfile::tempdir().unwrap();
    std::env::set_var("XDG_CONFIG_HOME", temp.path());
    std::env::set_var("XDG_DATA_HOME", temp.path());
    std::env::set_var("GSETTINGS_BACKEND", "memory");
    gtk::init().unwrap();
    let app = gtk::Application::builder()
        .application_id("io.github.leditor.Features160Test")
        .flags(gio::ApplicationFlags::NON_UNIQUE)
        .build();
    app.register(gio::Cancellable::NONE).unwrap();
    let e = create(&app);
    let tab = e.current().unwrap();
    let b = tab.source_buffer();
    assert_eq!(
        tab.view.smart_home_end(),
        sourceview5::SmartHomeEndType::Before
    );
    assert!(b.is_highlight_matching_brackets());
    let matched = Rc::new(Cell::new(false));
    let result = matched.clone();
    b.connect_bracket_matched(move |_, _, kind| {
        result.set(kind == sourceview5::BracketMatchType::Found)
    });
    e.choose_syntax("plain");
    for text in ["(one)", "[two]", "{three}"] {
        matched.set(false);
        b.set_text(text);
        b.place_cursor(&b.iter_at_offset(1));
        pump_until(|| matched.get());
    }
    e.actions["bracket-matching"].activate(None);
    assert!(!b.is_highlight_matching_brackets());
    e.actions["syntax-enable"].activate(None);
    e.actions["bracket-matching"].activate(None);
    assert!(b.is_highlight_matching_brackets());
    assert!(!b.is_highlight_syntax());
    let drawer = tab.view.space_drawer();
    assert!(!drawer.enables_matrix());
    e.actions["whitespace"].activate(None);
    assert!(drawer.enables_matrix());
    assert_eq!(
        drawer.types_for_locations(sourceview5::SpaceLocationFlags::ALL),
        sourceview5::SpaceTypeFlags::SPACE | sourceview5::SpaceTypeFlags::TAB
    );
    e.actions["auto-close"].activate(None);
    for (open, close) in [('(', ')'), ('[', ']'), ('{', '}'), ('\'', '\''), ('"', '"')] {
        b.set_text("");
        assert!(tab.view.type_delimiter(open));
        assert_eq!(tab.document.borrow().text, format!("{open}{close}"));
        assert_eq!(b.cursor_position(), 1);
        assert!(tab.view.type_delimiter(close));
        assert_eq!(b.cursor_position(), 2);
        b.undo();
        assert_eq!(tab.document.borrow().text, "");
        b.redo();
        assert_eq!(tab.document.borrow().text, format!("{open}{close}"));
        b.set_text("ação");
        b.select_range(&b.start_iter(), &b.end_iter());
        assert!(tab.view.type_delimiter(open));
        assert_eq!(tab.document.borrow().text, format!("{open}ação{close}"));
        let (s, t) = b.selection_bounds().unwrap();
        assert_eq!(b.text(&s, &t, true), "ação");
        b.undo();
        assert_eq!(tab.document.borrow().text, "ação");
    }
    b.set_text("can");
    b.place_cursor(&b.end_iter());
    assert!(!tab.view.type_delimiter('\''));
    b.set_text("\\");
    b.place_cursor(&b.end_iter());
    assert!(!tab.view.type_delimiter('"'));
    e.actions["auto-close"].activate(None);
    assert!(!tab.view.type_delimiter('('));
    e.actions["auto-close"].activate(None);
    tab.view.set_overwrite(true);
    assert!(!tab.view.type_delimiter('('));
    tab.view.set_overwrite(false);
    tab.view
        .emit_by_name::<()>("preedit-changed", &[&"compose"]);
    assert!(!tab.view.type_delimiter('('));
    tab.view.emit_by_name::<()>("preedit-changed", &[&""]);
    b.set_text("(");
    assert_eq!(tab.document.borrow().text, "(");
    for (input, start, end, expected) in [
        (
            "keep\nzebra\nbanana\napple\nlast",
            6,
            23,
            "keep\napple\nbanana\nzebra\nlast",
        ),
        (
            "keep\nzebra\napple\nlast",
            6,
            17,
            "keep\napple\nzebra\nlast",
        ),
        ("zebra\napple", 0, 11, "apple\nzebra"),
        ("zebra\napple\n", 0, 12, "apple\nzebra\n"),
        ("b\na\nb", 0, 5, "a\nb\nb"),
    ] {
        b.set_text(input);
        b.select_range(&b.iter_at_offset(start), &b.iter_at_offset(end));
        assert!(e.actions["sort-lines"].is_enabled());
        e.actions["sort-lines"].activate(None);
        assert_eq!(tab.document.borrow().text, expected);
        assert_eq!(
            e.actions["sort-lines"].state().unwrap().get::<bool>(),
            Some(false)
        );
        b.undo();
        assert_eq!(tab.document.borrow().text, input);
        b.redo();
        assert_eq!(tab.document.borrow().text, expected);
    }
    b.set_text("prefix cbbaa suffix");
    b.select_range(&b.iter_at_offset(7), &b.iter_at_offset(12));
    e.actions["sort-characters"].activate(None);
    assert_eq!(tab.document.borrow().text, "prefix aabbc suffix");
    b.undo();
    assert_eq!(tab.document.borrow().text, "prefix cbbaa suffix");
    b.place_cursor(&b.start_iter());
    assert!(!e.actions["sort-characters"].is_enabled());
    b.set_text(&"    ação  \t\n".repeat(300));
    e.actions["word-wrap"].activate(None);
    e.open_search();
    e.actions["go-to-line"].activate(None);
    assert!(e.goto.bar.is_visible());
    assert!(!e.search.bar.is_visible());
    e.goto.entry.set_text("240");
    e.goto.entry.emit_activate();
    assert_eq!(b.iter_at_offset(b.cursor_position()).line(), 239);
    drain();
    assert!(tab.scroll.vadjustment().value() > 0.0);
    let before = b.cursor_position();
    for invalid in ["0", "-1", "302", "1.5", "hello", "", "9999999999999999999"] {
        e.goto.entry.set_text(invalid);
        e.go_to_line();
        assert_eq!(b.cursor_position(), before);
    }
    for valid in ["1", "301", " 12 "] {
        e.goto.entry.set_text(valid);
        e.go_to_line();
        assert_eq!(
            b.iter_at_offset(b.cursor_position()).line(),
            valid.trim().parse::<i32>().unwrap() - 1
        );
    }
    e.open_search();
    assert!(!e.goto.bar.is_visible());
    assert!(e.search.bar.is_visible());
    e.actions["go-to-line"].activate(None);
    e.actions["go-to-line"].activate(None);
    assert!(!e.goto.bar.is_visible());
    assert!(!app.accels_for_action("win.go-to-line").is_empty());
    let path = temp.path().join("trim.txt");
    std::fs::write(&path, b"\xef\xbb\xbfbase\r\n").unwrap();
    let id = e.add_tab(Document::open(&path).unwrap());
    let saved = e.tab(id).unwrap();
    let buffer = saved.source_buffer();
    buffer.set_text("ação \t\n \t\nend\u{a0}  ");
    e.actions["trim-trailing"].activate(None);
    run(&e, Intent::Save(id));
    assert_eq!(saved.document.borrow().text, "ação\n\nend\u{a0}");
    assert_eq!(
        std::fs::read(&path).unwrap(),
        "\u{feff}ação\r\n\r\nend\u{a0}".as_bytes()
    );
    buffer.undo();
    assert_eq!(saved.document.borrow().text, "ação \t\n \t\nend\u{a0}  ");
    assert!(saved.document.borrow().is_dirty());
    buffer.redo();
    assert_eq!(saved.document.borrow().text, "ação\n\nend\u{a0}");
    buffer.set_text("done \t\ncurrent ");
    buffer.place_cursor(&buffer.end_iter());
    saved.view.grab_focus();
    drain();
    e.autosave_now();
    pump_until(|| !e.busy.get());
    assert_eq!(saved.document.borrow().text, "done\ncurrent ");
    assert_eq!(
        std::fs::read_to_string(&path).unwrap(),
        "\u{feff}done\r\ncurrent "
    );
    buffer.set_text("keep  ");
    e.file_choices.borrow_mut().push_back((true, None));
    run(&e, Intent::SaveAs(id));
    assert_eq!(saved.document.borrow().text, "keep  ");
    let next = e.add_tab(Document::default());
    let next = e.tab(next).unwrap();
    assert!(next.view.space_drawer().enables_matrix());
    assert!(next.view.type_delimiter('['));
    e.save_settings();
    let settings = session::load_settings().unwrap();
    for option in [
        "bracket-matching",
        "whitespace",
        "auto-close",
        "trim-trailing",
    ] {
        assert!(settings.boolean("settings", option).unwrap());
    }
    assert!(!settings.has_key("settings", "sort-lines").unwrap());
    e.open_goto();
    next.mark_unsupported(&e.strings);
    e.select(next.id);
    assert!(!e.goto.bar.is_visible());
    assert!(!e.actions["go-to-line"].is_enabled());
    assert!(!e.actions["sort-lines"].is_enabled());
    e.select(tab.id);
    e.open_goto();
    e.goto.entry.set_text("120");
    e.go_to_line();
    for theme in ["light", "dark"] {
        e.theme.replace(theme.into());
        e.apply_theme();
        capture(&e, &format!("160-goto-{theme}.png"));
    }
    e.window.destroy();
    let restored = create(&app);
    assert!(restored.trim_trailing.get());
    assert!(restored.auto_close.get());
    assert!(restored.whitespace.get());
    assert!(restored.bracket_matching.get());
    restored.window.destroy();
}

#[path = "ui_180_tests.rs"]
mod version180;

#[path = "ui_190_tests.rs"]
mod version190;

#[cfg(target_os = "linux")]
#[test]
#[ignore = "Requires X11, xdotool, bash and a window manager"]
fn integrated_terminal_sessions() {
    if crate::test_support::in_child_process(module_path!(), "integrated_terminal_sessions") {
        return;
    }
    let tmp = tempfile::tempdir().unwrap();
    let project = tmp.path().join("project with spaces");
    let home = tmp.path().join("home");
    std::fs::create_dir(&home).unwrap();
    std::fs::create_dir(&project).unwrap();
    std::fs::write(
        home.join(".bashrc"),
        "export STARTUP_OK=yes\nPS1='ready> '\n",
    )
    .unwrap();
    std::env::set_var("HOME", &home);
    std::env::set_var("SHELL", "/bin/bash");
    std::env::set_var("XDG_CONFIG_HOME", &home);
    std::env::set_var("XDG_DATA_HOME", &home);
    gtk::init().unwrap();
    let app = gtk::Application::builder()
        .application_id("io.github.leditor.TerminalTest")
        .flags(gio::ApplicationFlags::NON_UNIQUE)
        .build();
    app.register(gio::Cancellable::NONE).unwrap();
    let editor = create(&app);
    pump_until(|| editor.window.is_active());
    let key = |key: &str| {
        assert!(std::process::Command::new("xdotool")
            .args(["key", "--clearmodifiers", key])
            .status()
            .unwrap()
            .success());
    };
    key("ctrl+j");
    pump_until(|| editor.terminal.book.n_pages() == 1);
    let first = editor.terminal.current().unwrap();
    first.send(b"pwd > location; printf '%s' \"$STARTUP_OK\" > startup\r");
    pump_until(|| std::fs::read_to_string(home.join("startup")).is_ok_and(|v| v == "yes"));
    assert_eq!(
        std::fs::read_to_string(home.join("location"))
            .unwrap()
            .trim(),
        home.to_str().unwrap()
    );
    editor.load_folder(project.clone());
    key("ctrl+t");
    pump_until(|| editor.terminal.book.n_pages() == 2);
    let second = editor.terminal.current().unwrap();
    pump_until(|| second.view.width() > 0);
    let xid = std::process::Command::new("xdotool")
        .arg("getactivewindow")
        .output()
        .unwrap();
    let xid = String::from_utf8(xid.stdout).unwrap();
    let hover = |widget: &gtk::Widget| {
        let bounds = widget.compute_bounds(&editor.window).unwrap();
        assert!(std::process::Command::new("xdotool")
            .args([
                "mousemove",
                "--window",
                xid.trim(),
                &((bounds.x() + bounds.width() / 2.) as i32).to_string(),
                &((bounds.y() + bounds.height() / 2.) as i32).to_string(),
            ])
            .status()
            .unwrap()
            .success());
    };
    let doc = editor.current().unwrap();
    hover(doc.view.upcast_ref());
    pump_until(|| doc.view.has_focus());
    key("h");
    pump_until(|| doc.view.buffer().char_count() == 1);
    hover(editor.explorer.panel.upcast_ref());
    pump_until(|| editor.explorer.focused.get() && !doc.view.has_focus());
    key("x");
    hover(second.view.upcast_ref());
    pump_until(|| second.view.has_focus());
    key("z");
    pump_until(|| second.parser.borrow().screen().contents().contains('z'));
    key("ctrl+u");
    assert_eq!(doc.view.buffer().char_count(), 1);
    for scheme in ["dark", "light"] {
        editor.actions["theme"].activate(Some(&scheme.to_variant()));
        drain();
        let header = editor.terminal.book.first_child().unwrap();
        assert!(
            (header.height() - editor.tab_bar.height()).abs() <= 1,
            "terminal header {} vs document bar {}",
            header.height(),
            editor.tab_bar.height()
        );
        capture(&editor, &format!("terminal-{scheme}.png"));
    }
    let width = second.view.width();
    second.send(b"pwd > location; printf '\\033[31m%s\\033[0m\\n' 'color-ok'; sleep 1; echo ok > completed\r");
    pump_until(|| second.dot.is_visible());
    key("alt+Delete");
    click("Cancel");
    pump_until(|| editor.window.is_active() && second.view.has_focus());
    assert_eq!(editor.terminal.book.n_pages(), 2);
    key("ctrl+j");
    pump_until(|| !editor.terminal.book.is_visible());
    pump_until(|| project.join("completed").exists());
    key("ctrl+j");
    pump_until(|| editor.terminal.book.is_visible());
    assert_eq!(editor.terminal.book.n_pages(), 2);
    assert!(Rc::ptr_eq(&editor.terminal.current().unwrap(), &second));
    assert_eq!(
        std::fs::read_to_string(project.join("location"))
            .unwrap()
            .trim(),
        project.to_str().unwrap()
    );
    assert!(second
        .parser
        .borrow()
        .screen()
        .contents()
        .contains("color-ok"));
    let before = second.view.height();
    editor.terminal.split.set_position(100);
    pump_until(|| second.view.height() > before);
    assert_eq!(second.view.width(), width);
    key("ctrl+f");
    pump_until(|| editor.search.bar.is_visible());
    assert!(editor.terminal.book.is_visible());
    key("Escape");
    pump_until(|| !editor.search.bar.is_visible());
    second.view.grab_focus();
    key("ctrl+g");
    pump_until(|| editor.goto.bar.is_visible());
    assert!(editor.terminal.book.is_visible());
    key("Escape");
    pump_until(|| !editor.goto.bar.is_visible());
    second.view.grab_focus();
    second.send(b"sleep 60\r");
    pump_until(|| second.busy());
    key("ctrl+c");
    pump_until(|| !second.busy());
    // Record the actual foreground process so closure tests more than the widget count.
    second.send(b"sh -c 'echo $$ > job.pid; exec sleep 30'\r");
    pump_until(|| {
        std::fs::read_to_string(project.join("job.pid"))
            .is_ok_and(|v| v.trim().parse::<u32>().is_ok())
    });
    let pid: u32 = std::fs::read_to_string(project.join("job.pid"))
        .unwrap()
        .trim()
        .parse()
        .unwrap();
    let proc = std::path::PathBuf::from(format!("/proc/{pid}"));
    pump_until(|| second.busy());
    capture(&editor, "110-terminal.png");
    drop(second);
    key("alt+Delete");
    click("Close terminal");
    pump_until(|| editor.terminal.book.n_pages() == 1);
    pump_until(|| {
        !proc.exists()
            || std::fs::read_to_string(proc.join("stat")).is_ok_and(|v| v.contains(") Z "))
    });
    first.send(b"exit\r");
    pump_until(|| !editor.terminal.book.is_visible());
    assert!(!editor.actions["terminal-close"].is_enabled());
    editor.window.destroy();
}

#[path = "ui_sessions_tests.rs"]
mod session_windows;

#[path = "ui_markdown_live_tests.rs"]
mod markdown_live_tests;
