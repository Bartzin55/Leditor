#![allow(deprecated)] // Exercise the GTK dialogs used by the application.
use super::*;
use crate::session_catalog as catalog;

fn descendant<T: glib::object::IsA<gtk::Widget> + glib::types::StaticType>(
    w: &gtk::Widget,
) -> Option<T> {
    if let Ok(found) = w.clone().downcast::<T>() {
        return Some(found);
    }
    let mut child = w.first_child();
    while let Some(w) = child {
        if let Some(found) = descendant::<T>(&w) {
            return Some(found);
        }
        child = w.next_sibling();
    }
    None
}

fn dialog(title: &str) -> gtk::Dialog {
    let mut found = None;
    pump_until(|| {
        found = gtk::Window::list_toplevels()
            .into_iter()
            .filter_map(|w| w.downcast::<gtk::Dialog>().ok())
            .find(|w| w.is_visible() && w.title().as_deref() == Some(title));
        found.is_some()
    });
    found.unwrap()
}
fn enter_name(title: &str, name: &str) {
    let dlg = dialog(title);
    descendant::<gtk::Entry>(dlg.upcast_ref())
        .unwrap()
        .set_text(name);
    dlg.response(gtk::ResponseType::Ok);
}

#[test]
fn independent_windows_and_saved_sessions() {
    if crate::test_support::in_child_process(
        module_path!(),
        "independent_windows_and_saved_sessions",
    ) {
        return;
    }
    let home = tempfile::tempdir().unwrap();
    std::env::set_var("XDG_CONFIG_HOME", home.path());
    std::env::set_var("XDG_DATA_HOME", home.path());
    gtk::init().unwrap();
    let app = gtk::Application::builder()
        .application_id("io.github.leditor.SessionTests")
        .flags(gio::ApplicationFlags::NON_UNIQUE)
        .build();
    app.register(gio::Cancellable::NONE).unwrap();
    app.connect_activate(build);
    app.activate();
    let a = sessions::editors(&app).pop().unwrap();
    toggle(&a, "enable-autosave");
    toggle(&a, "restore-session");
    a.load_folder(home.path().to_owned());
    append(&a.current().unwrap(), "global");
    a.final_recovery().unwrap();
    toggle(&a, "new-window");
    let b = sessions::editors(&app).pop().unwrap();
    assert!(b.explorer.root.borrow().is_none());
    assert!(b.current().unwrap().document.borrow().text.is_empty());
    let moving = b.current().unwrap();
    append(&moving, "C unsaved");
    moving
        .view
        .buffer()
        .place_cursor(&moving.view.buffer().iter_at_offset(3));
    run(&b, Intent::Operation(Operation::TabWindow(moving.id)));
    let c = sessions::editors(&app).pop().unwrap();
    assert_eq!(sessions::editors(&app).len(), 3);
    assert_eq!(c.current().unwrap().view.buffer().cursor_position(), 3);
    assert!(c.current().unwrap().document.borrow().is_dirty());
    assert!(b.current().unwrap().document.borrow().text.is_empty());
    let folder_b = home.path().join("B");
    let folder_c = home.path().join("C");
    std::fs::create_dir(&folder_b).unwrap();
    std::fs::create_dir(&folder_c).unwrap();
    b.load_folder(folder_b);
    c.load_folder(folder_c.clone());
    append(&b.current().unwrap(), "B unsaved");
    b.request(Intent::Quit);
    click("Cancel");
    pump_until(|| !b.busy.get());
    assert!(b.window.is_visible());
    b.request(Intent::Quit);
    click("Don't save");
    pump_until(|| !b.busy.get());
    a.request(Intent::Quit);
    click("Don't save");
    pump_until(|| !a.busy.get());
    assert!(c.is_last_window());
    run(&c, Intent::Quit);
    let w = create(&app);
    assert_eq!(w.current().unwrap().document.borrow().text, "C unsaved");
    assert_eq!(w.explorer.root.borrow().as_ref(), Some(&folder_c));
    let dir = session::directory();
    toggle(&w, "session-save");
    enter_name("Save session", "");
    pump_until(|| !w.busy.get());
    let id = w.session_id.borrow().clone().unwrap();
    assert_eq!(catalog::Entry::read(&dir, &id).unwrap().name, "Session 1");
    let folder = home.path().join("project");
    std::fs::create_dir(&folder).unwrap();
    w.load_folder(folder.clone());
    append(&w.current().unwrap(), " in preset");
    toggle(&w, "session-save");
    pump_until(|| !w.busy.get());
    toggle(&w, "session-save-as");
    enter_name("Save session as…", "Session 1");
    pump_until(|| !w.busy.get());
    assert_eq!(catalog::list(&dir).unwrap().len(), 1);
    toggle(&w, "session-save-as");
    enter_name("Save session as…", "Projeto");
    pump_until(|| !w.busy.get());
    let project = w.session_id.borrow().clone().unwrap();
    assert_ne!(id, project);
    assert_eq!(w.recent_menu.n_items(), 2);
    toggle(&w, "session-close");
    pump_until(|| !w.busy.get());
    assert!(w.session_id.borrow().is_none());
    assert_eq!(w.current().unwrap().document.borrow().text, "C unsaved");
    toggle(&w, "session-manage");
    let dlg = dialog("Saved sessions");
    let list = descendant::<gtk::ListBox>(dlg.upcast_ref()).unwrap();
    let search = descendant::<gtk::SearchEntry>(dlg.upcast_ref()).unwrap();
    search.set_text("proJet");
    pump_until(|| {
        (0..2)
            .filter_map(|i| list.row_at_index(i))
            .filter(|r| r.is_child_visible())
            .count()
            == 1
    });
    let selected = (0..2)
        .filter_map(|i| list.row_at_index(i))
        .find(|r| r.is_child_visible())
        .unwrap();
    list.select_row(Some(&selected));
    click("Duplicate");
    pump_until(|| list.row_at_index(2).is_some());
    assert_eq!(catalog::list(&dir).unwrap().len(), 3);
    click("Rename");
    enter_name("Rename", "Projeto ABC");
    pump_until(|| dlg.is_visible());
    let selected = list.selected_row().unwrap();
    list.emit_by_name::<()>("row-activated", &[&selected]);
    pump_until(|| !w.busy.get());
    assert_eq!(w.session_id.borrow().as_ref(), Some(&project));
    assert_eq!(w.explorer.root.borrow().as_ref(), Some(&folder));
    run(&w, Intent::Quit);
    let w = create(&app);
    assert_eq!(w.session_id.borrow().as_ref(), Some(&project));
    assert_eq!(
        w.current().unwrap().document.borrow().text,
        "C unsaved in preset"
    );
    let other = create(&app);
    other.actions["session-open"].activate(Some(&project.to_variant()));
    pump_until(|| !other.busy.get());
    assert!(other.session_id.borrow().is_none());
    run(&other, Intent::Quit);
    // Delete an open preset; its tabs survive and the MRU drops it immediately.
    toggle(&w, "session-manage");
    let dlg = dialog("Saved sessions");
    let list = descendant::<gtk::ListBox>(dlg.upcast_ref()).unwrap();
    list.select_row(list.row_at_index(0).as_ref());
    click("Delete");
    click("Delete");
    pump_until(|| catalog::list(&dir).unwrap().len() == 2);
    assert!(w.session_id.borrow().is_none());
    assert_eq!(w.recent_menu.n_items(), 1);
    dlg.close();
    pump_until(|| !w.busy.get());
    assert_eq!(
        w.current().unwrap().document.borrow().text,
        "C unsaved in preset"
    );
    toggle(&w, "restore-session");
    w.request(Intent::Quit);
    click("Don't save");
    pump_until(|| !w.busy.get());
    let fresh = create(&app);
    assert!(fresh.current().unwrap().document.borrow().text.is_empty());
    assert!(fresh.explorer.root.borrow().is_none());
    for i in 1..=12 {
        let mut entry = catalog::Entry::new(format!("MRU {i}"));
        entry.opened = glib::real_time() + i;
        entry.write(&dir, &fresh.recovery_key()).unwrap();
    }
    fresh.update_recent();
    assert_eq!(fresh.recent_menu.n_items(), 10);
    assert_eq!(
        fresh
            .recent_menu
            .item_attribute_value(0, "label", None)
            .unwrap()
            .str(),
        Some("MRU 12")
    );
    fresh.window.destroy();
    let _ = std::fs::remove_dir_all(dir);
}
