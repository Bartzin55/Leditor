// SPDX-License-Identifier: GPL-3.0-or-later
#![cfg_attr(target_os = "windows", windows_subsystem = "windows")]
mod document;
mod ui;

use document::{Document, Loaded, OpenError};
use ui::{Action, Choice, View};

#[derive(Default)]
struct Editor {
    documents: Vec<Document>,
}

impl Editor {
    fn save(&mut self, view: &mut View, save_as: bool) -> bool {
        let Some(doc) = self.documents.get_mut(view.active()) else {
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
        if self
            .documents
            .get(view.active())
            .map_or(true, |d| d.path.is_some() && !view.modified())
        {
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
            Action::New => {
                view.show_document(None, &[]);
                self.documents.push(Document::default());
            }
            Action::Open => {
                let Some(path) = view.choose_open() else {
                    return false;
                };
                if let Some(index) = view.find(&path) {
                    view.select(index);
                    return true;
                }
                match Loaded::open(path) {
                    Ok(file) => {
                        view.show_document(file.meta.path.as_deref(), file.text());
                        self.documents.push(file.meta);
                    }
                    Err(error) => view.open_error(&error),
                }
            }
            Action::Close if self.may_leave(view) => {
                let index = view.active();
                if index >= self.documents.len() {
                    return false;
                }
                self.documents.remove(index);
                view.close_tab();
            }
            Action::Quit => {
                // Preflight every tab before removing any. Cancel keeps all buffers.
                for index in 0..self.documents.len() {
                    view.select(index);
                    if !self.may_leave(view) {
                        return false;
                    }
                }
            }
            Action::Save | Action::SaveAs => return self.save(view, action == Action::SaveAs),
            _ => return false,
        }
        true
    }
}

fn main() {
    std::process::exit(ui::run(&mut Editor::default()));
}
