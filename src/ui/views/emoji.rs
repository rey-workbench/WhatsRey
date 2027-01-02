use std::cell::{Cell, RefCell};
use std::rc::Rc;
use gtk4::prelude::*;
use gtk4::{Box as GtkBox, Button, FlowBox, Label, Orientation, Popover, ScrolledWindow, SearchEntry};
use crate::ui::state::SharedUi;

const CATS: &[(&str, &str)] = &[
    ("wa-mood-symbolic", "Smileys & Emotion"), ("wa-em-people-symbolic", "People & Body"),
    ("wa-em-nature-symbolic", "Animals & Nature"), ("wa-em-food-symbolic", "Food & Drink"),
    ("wa-em-act-symbolic", "Activities"), ("wa-em-travel-symbolic", "Travel & Places"),
    ("wa-em-obj-symbolic", "Objects"), ("wa-em-sym-symbolic", "Symbols"), ("wa-em-flag-symbolic", "Flags"),
];

fn load_emojis() -> Vec<(u8, String, String)> {
    let mut out = Vec::new();
    if let Ok(txt) = std::fs::read_to_string("assets/emojis.tsv") {
        for line in txt.lines() {
            let mut p = line.split('\t');
            let cat = p.next().and_then(|c| c.parse::<u8>().ok()).unwrap_or(0);
            if let Some(em) = p.next() {
                if !em.is_empty() { out.push((cat, em.to_string(), p.next().unwrap_or("").to_lowercase())); }
            }
        }
    }
    if out.is_empty() {
        for em in ["😀", "😂", "😍", "😎", "🤔", "😭", "👍", "🙏", "❤️", "🔥", "✨", "🎉"] { out.push((0, em.into(), String::new())); }
    }
    out
}

fn fill_grid(grid: &FlowBox, lbl: &Label, items: &[(u8, String, String)], cat: u8, q: &str, ui: &SharedUi) {
    while let Some(c) = grid.first_child() { grid.remove(&c); }
    lbl.set_text(if q.is_empty() { CATS.get(cat as usize).map_or("Emoji", |c| c.1) } else { "Hasil Pencarian" });
    let mut shown = 0usize;
    for (c, em, kw) in items {
        if q.is_empty() { if *c != cat { continue; } }
        else { if shown >= 160 || (!kw.contains(q) && !em.contains(q)) { continue; } }
        let btn = Button::with_label(em);
        btn.add_css_class("emoji-btn");
        if !kw.is_empty() { btn.set_tooltip_text(Some(kw)); }
        let (u, s) = (ui.clone(), em.clone());
        btn.connect_clicked(move |_| {
            if let Some(e) = u.borrow().entry.as_ref() {
                let mut pos = e.position(); e.insert_text(&s, &mut pos); e.set_position(pos); e.grab_focus();
            }
        });
        grid.insert(&btn, -1);
        shown += 1;
    }
}

pub fn build_emoji_popover(ui: SharedUi) -> Popover {
    let pop = Popover::new(); pop.set_has_arrow(false); pop.add_css_class("msg-pop");
    let col = GtkBox::new(Orientation::Vertical, 6);
    col.add_css_class("wa-pop-box"); col.set_size_request(356, 370);

    let items = Rc::new(RefCell::new(load_emojis()));
    let active_cat = Rc::new(Cell::new(0u8));
    let tabs_box = GtkBox::new(Orientation::Horizontal, 2);
    let mut tab_btns: Vec<Button> = Vec::with_capacity(9);
    let search = SearchEntry::new(); search.add_css_class("wa-search"); search.set_placeholder_text(Some("Cari Emoji"));
    let cat_lbl = Label::new(Some(CATS[0].1)); cat_lbl.add_css_class("contact-time"); cat_lbl.set_xalign(0.0);
    let grid = FlowBox::builder().max_children_per_line(8).selection_mode(gtk4::SelectionMode::None).build();

    for (i, (ico, title)) in CATS.iter().enumerate() {
        let t = Button::from_icon_name(ico);
        t.add_css_class("em-tab"); t.set_hexpand(true); t.set_tooltip_text(Some(title));
        if i == 0 { t.add_css_class("em-tab-active"); }
        tabs_box.append(&t); tab_btns.push(t);
    }
    let tab_btns = Rc::new(tab_btns);
    for (i, t) in tab_btns.iter().enumerate() {
        let (tb, ac, g, l, it, u) = (tab_btns.clone(), active_cat.clone(), grid.clone(), cat_lbl.clone(), items.clone(), ui.clone());
        t.connect_clicked(move |_| {
            ac.set(i as u8);
            for (j, b) in tb.iter().enumerate() { if j == i { b.add_css_class("em-tab-active"); } else { b.remove_css_class("em-tab-active"); } }
            fill_grid(&g, &l, &it.borrow(), i as u8, "", &u);
        });
    }
    fill_grid(&grid, &cat_lbl, &items.borrow(), 0, "", &ui);
    let (g_c, l_c, i_c, ac_c, u_c) = (grid.clone(), cat_lbl.clone(), items.clone(), active_cat.clone(), ui.clone());
    search.connect_search_changed(move |e| fill_grid(&g_c, &l_c, &i_c.borrow(), ac_c.get(), &e.text().to_lowercase(), &u_c));

    col.append(&tabs_box); col.append(&search); col.append(&cat_lbl);
    col.append(&ScrolledWindow::builder().child(&grid).vexpand(true).build());
    pop.set_child(Some(&col));
    pop
}
