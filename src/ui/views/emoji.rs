use std::cell::RefCell;
use std::rc::Rc;
use gtk4::prelude::*;
use gtk4::{Box as GtkBox, Button, FlowBox, Orientation, Popover, ScrolledWindow, SearchEntry};
use crate::ui::state::SharedUi;

fn load_emojis() -> Vec<(String, String)> {
    let mut out = Vec::new();
    if let Ok(txt) = std::fs::read_to_string("assets/emojis.tsv") {
        for line in txt.lines() {
            let mut p = line.split('\t');
            if let Some(em) = p.next() {
                if !em.is_empty() {
                    let kw = p.next().unwrap_or("").to_lowercase();
                    out.push((em.to_string(), kw));
                }
            }
        }
    }
    if out.is_empty() {
        for em in ["😀", "😂", "🥹", "😍", "🥰", "😘", "😎", "🤔", "😢", "😭", "😡", "😱", "👍", "👎", "🙏", "❤️", "🔥", "✨", "💯", "🎉", "✅", "❌", "🚀", "👀"] {
            out.push((em.into(), String::new()));
        }
    }
    out
}

fn fill_grid(grid: &FlowBox, items: &[(String, String)], q: &str, ui: &SharedUi, pop: &Popover) {
    while let Some(c) = grid.first_child() { grid.remove(&c); }
    for (em, kw) in items.iter().filter(|(e, k)| q.is_empty() || k.contains(q) || e.contains(q)).take(160) {
        let btn = Button::with_label(em);
        btn.add_css_class("icon-btn");
        let (u, p, s) = (ui.clone(), pop.clone(), em.clone());
        btn.connect_clicked(move |_| {
            if let Some(e) = u.borrow().entry.as_ref() {
                let mut pos = e.position();
                e.insert_text(&s, &mut pos);
                e.set_position(pos);
            }
            p.popdown();
        });
        grid.insert(&btn, -1);
    }
}

pub fn build_emoji_popover(ui: SharedUi) -> Popover {
    let pop = Popover::new();
    let col = GtkBox::new(Orientation::Vertical, 6);
    col.set_size_request(320, 300);

    let items = Rc::new(RefCell::new(load_emojis()));
    let search = SearchEntry::new();
    search.add_css_class("wa-search");
    search.set_placeholder_text(Some("Cari emoji..."));

    let grid = FlowBox::builder().max_children_per_line(8).selection_mode(gtk4::SelectionMode::None).build();
    fill_grid(&grid, &items.borrow(), "", &ui, &pop);

    let (g_c, i_c, u_c, p_c) = (grid.clone(), items.clone(), ui.clone(), pop.clone());
    search.connect_search_changed(move |e| {
        fill_grid(&g_c, &i_c.borrow(), &e.text().to_lowercase(), &u_c, &p_c);
    });

    col.append(&search);
    col.append(&ScrolledWindow::builder().child(&grid).vexpand(true).build());
    pop.set_child(Some(&col));
    pop
}
