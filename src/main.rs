// SPDX-License-Identifier: GPL-3.0-or-later
#![cfg_attr(target_os = "windows", windows_subsystem = "windows")]
mod document;
mod engine;
mod explorer;
mod file_kind;
mod session;
mod terminal;
mod ui;

use document::{Loaded, OpenError};
use ui::{Action, Choice, View};

struct Editor;

impl Editor {
    fn save(&mut self, view: &mut View, save_as: bool) -> bool {
        let current = view.path();
        let path = match current.as_deref() {
            Some(path) if !save_as => path.to_owned(),
            _ => match view.choose_save(current.as_deref()) {
                Some(path) => path,
                None => return false,
            },
        };
        if !view.write(&path) {
            return false;
        }
        view.saved(&path);
        true
    }

    fn may_leave(&mut self, view: &mut View) -> bool {
        if view.active() >= view.count() || !view.needs_prompt() {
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
                view.show_document(None, &[], false);
            }
            Action::Open => {
                let Some(path) = view.choose_open() else {
                    return false;
                };
                if let Some(index) = view.find(&path) {
                    view.select(index);
                    return true;
                }
                match Loaded::open(path.clone()) {
                    Ok(file) => {
                        view.show_document(file.meta.path.as_deref(), file.text(), file.meta.bom);
                    }
                    Err(OpenError::Pdf) => view.show_binary(&path, true),
                    Err(OpenError::InvalidUtf8) => view.show_binary(&path, false),
                    Err(error) => {
                        view.open_error(&error);
                        return false;
                    }
                }
            }
            Action::Close if self.may_leave(view) => {
                let index = view.active();
                if index >= view.count() {
                    return false;
                }
                view.close_tab();
            }
            Action::Duplicate => {
                if view.active() >= view.count() {
                    return false;
                }
                view.duplicate();
            }
            Action::Rename => return view.rename(),
            Action::CloseAll | Action::Quit => {
                if action == Action::CloseAll && !view.confirm_close_all() {
                    return false;
                }
                let previous = view.active();
                // Preflight every tab before removing any. Cancel keeps all buffers.
                for index in 0..view.count() {
                    view.select(index);
                    if !self.may_leave(view) {
                        view.select(previous);
                        return false;
                    }
                }
                if action == Action::CloseAll {
                    while view.count() > 0 {
                        view.select(view.count() - 1);
                        view.close_tab();
                    }
                }
            }
            Action::Save | Action::SaveAs => return self.save(view, action == Action::SaveAs),
            _ => return false,
        }
        if view.count() == 0 && matches!(action, Action::Close | Action::CloseAll) {
            view.show_document(None, &[], false);
        }
        true
    }
}

fn main() {
    std::process::exit(ui::run(&mut Editor));
}
