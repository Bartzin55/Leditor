// SPDX-License-Identifier: GPL-3.0-or-later
#![cfg_attr(target_os = "windows", windows_subsystem = "windows")]
mod document;
mod ui;

use document::{Document, Loaded, OpenError};
use ui::{Action, Choice, View};

#[derive(Default)]
struct Editor {
    document: Option<Document>,
}

impl Editor {
    fn save(&mut self, view: &mut View, save_as: bool) -> bool {
        let Some(doc) = &mut self.document else {
            return false;
        };
        let path = match doc.path.as_deref() {
            Some(path) if !save_as => path.to_owned(),
            _ => match view.choose_save(doc.path.as_deref()) {
                Some(path) => path,
                None => return false,
            },
        };
        if !view.write(&path, doc.bom) {
            return false;
        }
        view.saved(&path);
        doc.path = Some(path);
        true
    }

    fn may_leave(&mut self, view: &mut View) -> bool {
        if self.document.is_none() || !view.modified() {
            return true;
        }
        match view.confirm() {
            Choice::Save => self.save(view, false),
            Choice::Discard => true,
            Choice::Cancel => false,
        }
    }

    fn handle(&mut self, view: &mut View, action: Action) -> bool {
        match action {
            Action::New if self.may_leave(view) => {
                view.show_document(None, &[]);
                self.document = Some(Document::default());
            }
            Action::Open => {
                let Some(path) = view.choose_open() else {
                    return false;
                };
                if !self.may_leave(view) {
                    return false;
                }
                // Read after any requested save, including when reopening the same path.
                match Loaded::open(path) {
                    Ok(file) => {
                        view.show_document(file.meta.path.as_deref(), file.text());
                        self.document = Some(file.meta);
                    }
                    Err(error) => view.open_error(&error),
                }
            }
            Action::Close if self.may_leave(view) => {
                view.show_welcome();
                self.document = None;
            }
            Action::Quit => return self.may_leave(view),
            Action::Save | Action::SaveAs => return self.save(view, action == Action::SaveAs),
            _ => return false,
        }
        true
    }
}

fn main() {
    std::process::exit(ui::run(&mut Editor::default()));
}
