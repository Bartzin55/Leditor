use super::*;

impl Editor {
    pub(super) fn setup_table_picker(self: &Rc<Self>) {
        let grid = gtk::Grid::builder()
            .column_spacing(2)
            .row_spacing(2)
            .build();
        self.actions["md-table"]
            .bind_property("enabled", &grid, "sensitive")
            .sync_create()
            .build();
        let caption = gtk::Label::new(Some("2 × 2"));
        grid.attach(&caption, 0, 10, 10, 1);
        for i in 0..100 {
            let button = gtk::Button::new();
            let (col, row) = (i % 10, i / 10);
            button.add_css_class("md-grid-cell");
            button.set_tooltip_text(Some(&format!("{} × {}", col + 1, row + 1)));
            grid.attach(&button, col as i32, row as i32, 1, 1);
            let weak_grid = grid.downgrade();
            let text = caption.downgrade();
            let highlight = move || {
                if let (Some(grid), Some(text)) = (weak_grid.upgrade(), text.upgrade()) {
                    text.set_text(&format!("{} × {}", col + 1, row + 1));
                    for y in 0..10 {
                        for x in 0..10 {
                            if let Some(cell) = grid.child_at(x, y) {
                                if x <= col as i32 && y <= row as i32 {
                                    cell.add_css_class("picked");
                                } else {
                                    cell.remove_css_class("picked");
                                }
                            }
                        }
                    }
                }
            };
            let motion = gtk::EventControllerMotion::new();
            let hover = highlight.clone();
            motion.connect_enter(move |_, _, _| hover());
            button.add_controller(motion);
            let focus = gtk::EventControllerFocus::new();
            focus.connect_enter(move |_| highlight());
            button.add_controller(focus);
            let weak = Rc::downgrade(self);
            button.connect_clicked(move |b| {
                let mut parent = b.parent();
                let mut outer = None;
                while let Some(w) = parent {
                    parent = w.parent();
                    if let Ok(popover) = w.downcast::<gtk::Popover>() {
                        outer = Some(popover);
                    }
                }
                if let Some(popover) = outer {
                    popover.popdown();
                }
                if let Some(e) = weak.upgrade() {
                    e.markdown_format("md-table", col + 1, row + 1);
                }
            });
        }
        // GTK may give nested submenus their own popover. Register the
        // custom child with the popover that owns its placeholder.
        fn attach(w: &gtk::Widget, grid: &gtk::Grid) -> bool {
            if let Some(menu) = w.downcast_ref::<gtk::PopoverMenu>() {
                if menu.add_child(grid, "md-table-grid") {
                    return true;
                }
            }
            let mut child = w.first_child();
            while let Some(c) = child {
                if attach(&c, grid) {
                    return true;
                }
                child = c.next_sibling();
            }
            false
        }
        if !self.menubar.add_child(&grid, "md-table-grid") {
            let attached = attach(self.menubar.upcast_ref(), &grid);
            debug_assert!(attached, "missing table menu placeholder");
        }
    }

    pub(super) fn markdown_format(&self, name: &str, cols: usize, rows: usize) {
        if self.busy.get() || self.only_view.get() {
            return;
        }
        let Some(tab) = self.current().filter(|t| {
            t.is_text() && crate::markdown::is_markdown(t.document.borrow().path.as_deref())
        }) else {
            return;
        };
        let b = tab.view.buffer();
        let cursor = b.iter_at_offset(b.cursor_position());
        b.begin_user_action();
        let marker = match name {
            "md-bold" => Some("**"),
            "md-italic" => Some("*"),
            "md-strike" => Some("~~"),
            "md-highlight" => Some("=="),
            "md-code" => Some("``"),
            _ => None,
        };
        if let Some(marker) = marker {
            let (mut start, mut end) = b.selection_bounds().unwrap_or_else(|| {
                let (mut start, mut end) = (cursor, cursor);
                if cursor.inside_word() || cursor.starts_word() || cursor.ends_word() {
                    if !start.starts_word() {
                        start.backward_word_start();
                    }
                    if !end.ends_word() {
                        end.forward_word_end();
                    }
                }
                (start, end)
            });
            let original = start.offset();
            let n = end.offset() - original;
            let content = b.text(&start, &end, true);
            let mut delimiter = marker.to_owned();
            if name == "md-code" && content.contains('`') {
                let longest = content.split(|c| c != '`').map(str::len).max().unwrap_or(0);
                delimiter = "`".repeat((longest + 1).max(marker.len()));
            }
            let pad = name == "md-code" && (content.starts_with('`') || content.ends_with('`'));
            let prefix = format!("{delimiter}{}", if pad { " " } else { "" });
            let suffix = format!("{}{delimiter}", if pad { " " } else { "" });
            b.insert(&mut end, &suffix);
            start = b.iter_at_offset(original);
            b.insert(&mut start, &prefix);
            let offset = original + prefix.len() as i32;
            b.select_range(&b.iter_at_offset(offset + n), &b.iter_at_offset(offset));
        } else if let Some(level) = name
            .strip_prefix("md-h")
            .and_then(|s| s.parse::<usize>().ok())
        {
            let mut start = cursor;
            start.set_line_offset(0);
            let mut end = start;
            if !end.ends_line() {
                end.forward_to_line_end();
            }
            let old = b.text(&start, &end, true);
            let hashes = old.bytes().take_while(|c| *c == b'#').count();
            let skip = if (1..=6).contains(&hashes) && old[hashes..].starts_with(' ') {
                hashes + 1
            } else {
                0
            };
            let mut prev = start;
            let before = start.is_start()
                || prev.backward_char() && prev.backward_char() && prev.char() != '\n';
            let mut next = end;
            let after = !next.forward_char() || !next.ends_line();
            let prefix = format!("{}{} ", if before { "\n" } else { "" }, "#".repeat(level));
            let offset =
                start.offset() + prefix.len() as i32 + (cursor.line_offset() - skip as i32).max(0);
            b.delete(&mut start, &mut end);
            b.insert(
                &mut start,
                &format!("{prefix}{}{}", &old[skip..], if after { "\n" } else { "" }),
            );
            b.place_cursor(&b.iter_at_offset(offset));
        } else {
            let (body, blank, inside) = match name {
                "md-ul" => ("- \n- \n- ".into(), false, 2),
                "md-ol" => ("1. \n2. \n3. ".into(), false, 3),
                "md-task" => ("- [ ] \n- [ ] \n- [ ] ".into(), false, 6),
                "md-fence" => ("```\n\n```".into(), false, 4),
                "md-rule" => ("---".into(), true, 3),
                "md-table" => {
                    let row = |v: &str| {
                        if cols == 1 {
                            format!("| {v} |")
                        } else {
                            vec![v; cols].join(" | ")
                        }
                    };
                    let mut lines = vec![
                        row(&self.strings.text("md-cell-head")),
                        if cols == 1 {
                            "|-|".into()
                        } else {
                            vec!["-"; cols].join("|")
                        },
                    ];
                    for _ in 1..rows {
                        lines.push(row(&self.strings.text("md-cell-text")));
                    }
                    (lines.join("\n"), true, 0)
                }
                _ => {
                    b.end_user_action();
                    return;
                }
            };
            let mut end = cursor;
            if !end.ends_line() {
                end.forward_to_line_end();
            }
            let prefix = if blank { "\n\n" } else { "\n" };
            let offset = end.offset() + prefix.len() as i32 + inside;
            let trailing = if end.is_end() { "\n" } else { "" };
            b.insert(&mut end, &format!("{prefix}{body}{trailing}"));
            b.place_cursor(&b.iter_at_offset(offset));
        }
        b.end_user_action();
        tab.view.grab_focus();
        tab.view.scroll_mark_onscreen(&b.get_insert());
    }
}
