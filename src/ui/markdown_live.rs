//! Live presentation decorates the existing source buffer. Overlay widgets are
//! outside the buffer, so saving, undo and clipboard operations see plain Markdown.
use super::*;
use comrak::{nodes::NodeValue, Arena};
use std::path::PathBuf;

#[derive(Clone, PartialEq)]
struct Context {
    file: Option<PathBuf>,
    project: Option<PathBuf>,
    offline: bool,
    zoom: f64,
    light: bool,
    language: String,
}

struct Block {
    source: String,
    destinations: Vec<String>,
    line: i32,
    preview: crate::markdown::MarkdownPreview,
    slot: gtk::Box,
    _size_watch: gtk::WidgetPaintable,
    space: gtk::TextTag,
    position: Option<(i32, i32)>,
}
#[derive(Default)]
pub struct Live {
    context: RefCell<Option<Context>>,
    pending: RefCell<Option<glib::SourceId>>,
    tags: RefCell<Vec<gtk::TextTag>>,
    blocks: RefCell<Vec<Block>>,
    ticking: Cell<bool>,
    free_slots: RefCell<Vec<gtk::Box>>,
}

impl Live {
    pub(super) fn set_enabled(&self, e: &Editor, t: &Rc<Tab>, on: bool) {
        if !on && self.context.borrow().is_none() {
            return;
        }
        let context = on.then(|| Context {
            file: t.document.borrow().path.clone(),
            project: e.explorer.root.borrow().clone(),
            offline: e.internet_disabled.get(),
            zoom: e.zoom.get(),
            light: e.preview_light(),
            language: e.strings.language().into(),
        });
        if *self.context.borrow() == context {
            return;
        }
        let previous = self.context.replace(context.clone());
        let restyle = previous.zip(context).filter(|(old, new)| {
            old.file == new.file
                && old.project == new.project
                && old.offline == new.offline
                && old.language == new.language
        });
        if let Some((old, new)) = restyle {
            for block in self.blocks.borrow().iter() {
                if old.zoom != new.zoom {
                    block.preview.set_zoom(new.zoom);
                }
                if old.light != new.light {
                    block.preview.set_theme(new.light);
                }
            }
        } else {
            self.clear(t);
        }
        self.schedule(t, &e.strings);
    }
    fn clear(&self, t: &Tab) {
        if let Some(timer) = self.pending.take() {
            timer.remove();
        }
        let table = t.view.buffer().tag_table();
        for tag in self.tags.take() {
            table.remove(&tag);
        }
        for block in self.blocks.take() {
            self.release(block, &table);
        }
    }
    // TextView overlays belong to its scrolling text window. Recycle a small
    // empty container after detaching a preview, including pending image loads.
    fn release(&self, block: Block, table: &gtk::TextTagTable) {
        block.slot.remove(&block.preview.content);
        block.slot.set_visible(false);
        self.free_slots.borrow_mut().push(block.slot);
        table.remove(&block.space);
    }

    pub(super) fn schedule(&self, t: &Rc<Tab>, strings: &Rc<I18n>) {
        if self.context.borrow().is_none() {
            return;
        }
        if let Some(timer) = self.pending.take() {
            timer.remove();
        }
        let weak = Rc::downgrade(t);
        let strings = Rc::clone(strings);
        self.pending.replace(Some(glib::timeout_add_local_once(
            std::time::Duration::from_millis(65),
            move || {
                if let Some(t) = weak.upgrade() {
                    t.live_state.pending.take();
                    t.live_state.render(&t, &strings);
                }
            },
        )));
    }
    fn render(&self, t: &Rc<Tab>, strings: &I18n) {
        let Some(ctx) = self.context.borrow().clone() else {
            return;
        };
        let b = t.view.buffer();
        let table = b.tag_table();
        for tag in self.tags.take() {
            table.remove(&tag);
        }
        let mut styles = std::collections::HashMap::new();
        let mut apply = |name: &'static str, start: &gtk::TextIter, end: &gtk::TextIter| {
            if start >= end {
                return;
            }
            let tag = styles.entry(name).or_insert_with(|| {
                let tag = gtk::TextTag::new(None);
                match name {
                    "hide" => tag.set_invisible(true),
                    "bold" => tag.set_weight(700),
                    "italic" => tag.set_style(gtk::pango::Style::Italic),
                    "strike" => tag.set_strikethrough(true),
                    "highlight" => {
                        tag.set_background(Some("#f4d750"));
                        tag.set_foreground(Some("#202020"));
                    }
                    "code" => {
                        tag.set_family(Some("monospace"));
                        tag.set_background(Some(if ctx.light { "#e6e6e6" } else { "#373737" }));
                    }
                    "link" => tag.set_underline(gtk::pango::Underline::Single),
                    _ => {
                        let level = name.as_bytes()[1] - b'1';
                        tag.set_weight(700);
                        tag.set_scale(1.8 - f64::from(level) * 0.15);
                    }
                }
                table.add(&tag);
                self.tags.borrow_mut().push(tag.clone());
                tag
            });
            b.apply_tag(tag, start, end);
        };
        let text = t.document.borrow().text.clone();
        let arena = Arena::new();
        let mut opts = crate::markdown::options();
        opts.parse.sourcepos_chars = true;
        let root = comrak::parse_document(&arena, &text, &opts);
        let mut old = self.blocks.take();
        for cached in &old {
            b.remove_tag(&cached.space, &b.start_iter(), &b.end_iter());
        }
        let caret = b.iter_at_offset(b.cursor_position());
        let selection = b.selection_bounds();
        let mut blocks = Vec::new();
        for block in root.children() {
            let sp = block.data.borrow().sourcepos;
            if sp.start.line == 0 || sp.end.line == 0 {
                continue;
            }
            let Some(start) = b.iter_at_line((sp.start.line - 1) as i32) else {
                continue;
            };
            let Some(mut end) = b.iter_at_line((sp.end.line - 1) as i32) else {
                continue;
            };
            if !end.ends_line() {
                end.forward_to_line_end();
            }
            let active = caret >= start && caret <= end
                || selection.is_some_and(|(a, z)| a <= end && z >= start);
            let complex = match &block.data.borrow().value {
                NodeValue::Paragraph => false,
                NodeValue::Heading(h) => h.closed || h.setext,
                _ => true,
            } || block.descendants().any(|n| {
                !matches!(
                    n.data.borrow().value,
                    NodeValue::Paragraph
                        | NodeValue::Heading(_)
                        | NodeValue::Text(_)
                        | NodeValue::Strong
                        | NodeValue::Emph
                        | NodeValue::Strikethrough
                        | NodeValue::Highlight
                        | NodeValue::Code(_)
                        | NodeValue::SoftBreak
                        | NodeValue::LineBreak
                )
            });
            if complex && !active && start < end {
                let source = b.text(&start, &end, true).to_string();
                let destinations = block
                    .descendants()
                    .filter_map(|n| match &n.data.borrow().value {
                        NodeValue::Image(l) | NodeValue::Link(l) => Some(l.url.clone()),
                        _ => None,
                    })
                    .collect::<Vec<_>>();
                let mut overlay = if let Some(i) = old
                    .iter()
                    .position(|o| o.source == source && o.destinations == destinations)
                {
                    old.remove(i)
                } else {
                    let preview = crate::markdown::MarkdownPreview::from_node(
                        root,
                        Some(block),
                        ctx.file.clone(),
                        &t.scroll,
                        strings,
                        ctx.project.clone(),
                        ctx.offline,
                    );
                    preview.content.set_margin_top(0);
                    preview.content.set_margin_bottom(0);
                    preview.content.set_margin_start(0);
                    preview.content.set_margin_end(0);
                    preview.set_zoom(ctx.zoom);
                    preview.set_theme(ctx.light);
                    let click = gtk::GestureClick::new();
                    click.set_propagation_phase(gtk::PropagationPhase::Capture);
                    let weak = Rc::downgrade(t);
                    click.connect_pressed(move |g, _, _, _| {
                        if let Some(t) = weak.upgrade() {
                            let widget = g.widget();
                            let line = t
                                .live_state
                                .blocks
                                .borrow()
                                .iter()
                                .find(|o| widget.as_ref() == Some(o.preview.content.upcast_ref()))
                                .map(|o| o.line);
                            if let Some(iter) = line.and_then(|l| t.view.buffer().iter_at_line(l)) {
                                t.view.buffer().place_cursor(&iter);
                                t.view.grab_focus();
                                g.set_state(gtk::EventSequenceState::Claimed);
                            }
                        }
                    });
                    preview.content.add_controller(click);
                    let slot = self.free_slots.borrow_mut().pop().unwrap_or_else(|| {
                        let slot = gtk::Box::new(gtk::Orientation::Vertical, 0);
                        t.view.add_overlay(&slot, 0, 0);
                        slot
                    });
                    slot.append(&preview.content);
                    slot.set_visible(true);
                    let space = gtk::TextTag::new(None);
                    table.add(&space);
                    space.set_scale(0.01);
                    space.set_foreground_rgba(Some(&gtk::gdk::RGBA::TRANSPARENT));
                    let size_watch = gtk::WidgetPaintable::new(Some(&preview.content));
                    let weak = Rc::downgrade(t);
                    size_watch.connect_invalidate_size(move |_| {
                        if let Some(t) = weak.upgrade() {
                            t.live_state.layout(&t);
                        }
                    });
                    Block {
                        _size_watch: size_watch,
                        source,
                        destinations,
                        line: start.line(),
                        preview,
                        slot,
                        space,
                        position: None,
                    }
                };
                overlay.line = start.line();
                let mut second = start;
                second.forward_char();
                apply("hide", &second, &end);
                b.apply_tag(&overlay.space, &start, &second);
                blocks.push(overlay);
                continue;
            }
            for node in block.descendants() {
                let data = node.data.borrow();
                let (style, markers) = match &data.value {
                    NodeValue::Heading(h) => (
                        ["h1", "h2", "h3", "h4", "h5", "h6"][usize::from(h.level - 1)],
                        0,
                    ),
                    NodeValue::Strong => ("bold", 2),
                    NodeValue::Emph => ("italic", 1),
                    NodeValue::Strikethrough => ("strike", 2),
                    NodeValue::Highlight => ("highlight", 2),
                    NodeValue::Code(c) => ("code", c.num_backticks as i32),
                    NodeValue::Link(_) => ("link", 0),
                    _ => continue,
                };
                let pos = data.sourcepos;
                if pos.start.line == 0 || pos.end.line == 0 {
                    continue;
                }
                let at = |line: usize, col: usize| {
                    let mut it = b.iter_at_line((line - 1) as i32)?;
                    let mut last = it;
                    if !last.ends_line() {
                        last.forward_to_line_end();
                    }
                    it.set_line_offset((col as i32).min(last.line_offset()));
                    Some(it)
                };
                let (Some(a), Some(z)) = (
                    at(pos.start.line, pos.start.column.saturating_sub(1)),
                    at(pos.end.line, pos.end.column),
                ) else {
                    continue;
                };
                apply(style, &a, &z);
                if caret >= a && caret <= z || selection.is_some_and(|(s, e)| s < z && e > a) {
                    continue;
                }
                if markers > 0 && z.offset() - a.offset() >= 2 * markers {
                    apply("hide", &a, &b.iter_at_offset(a.offset() + markers));
                    apply("hide", &b.iter_at_offset(z.offset() - markers), &z);
                } else if matches!(data.value, NodeValue::Heading(_)) {
                    let mut m = a;
                    while m.char() == '#' {
                        m.forward_char();
                    }
                    if m > a && m.char() == ' ' {
                        m.forward_char();
                        apply("hide", &a, &m);
                    }
                }
            }
        }
        for block in old {
            self.release(block, &table);
        }
        self.blocks.replace(blocks);
        self.layout(t);
    }
    pub(super) fn layout(&self, t: &Rc<Tab>) {
        if self.context.borrow().is_some() && !self.ticking.replace(true) {
            let weak = Rc::downgrade(t);
            t.view.add_tick_callback(move |_, _| {
                let Some(t) = weak.upgrade() else {
                    return glib::ControlFlow::Break;
                };
                let mut blocks = t.live_state.blocks.borrow_mut();
                if blocks.is_empty() {
                    t.live_state.ticking.set(false);
                    return glib::ControlFlow::Break;
                }
                let width = (t.view.visible_rect().width() - 12).max(32);
                let mut changed = false;
                for block in blocks.iter_mut() {
                    let w = &block.preview.content;
                    if w.width_request() != width {
                        changed = true;
                        w.set_width_request(width);
                    }
                    let height = w.measure(gtk::Orientation::Vertical, width).1.max(4);
                    if block.space.pixels_above_lines() != height {
                        changed = true;
                        block.space.set_pixels_above_lines(height);
                    }
                    if let Some(iter) = t.view.buffer().iter_at_line(block.line) {
                        let rect = t.view.iter_location(&iter);
                        let pos = (rect.x(), rect.y() - height);
                        if block.position != Some(pos) {
                            t.view.move_overlay(&block.slot, pos.0, pos.1);
                            changed = true;
                            block.position = Some(pos);
                        }
                    }
                }
                if changed {
                    glib::ControlFlow::Continue
                } else {
                    t.live_state.ticking.set(false);
                    glib::ControlFlow::Break
                }
            });
        }
    }
}
