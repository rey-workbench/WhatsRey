use gtk4::prelude::*;
use gtk4::{Box as GtkBox, Button, Entry, Label, ListBox, MenuButton, Orientation, Popover, ScrolledWindow, SearchEntry, SelectionMode};
use crate::config::APP_NAME;
use crate::store::chat;
use crate::ui::state::{FilterMode, SharedUi};
use super::{chat_view, contacts};

fn chip(label: &str, active: bool) -> Button {
    let b = Button::with_label(label);
    b.add_css_class("wa-chip");
    if active { b.add_css_class("wa-chip-active"); }
    b
}

pub fn build_sidebar(ui: SharedUi) -> GtkBox {
    let root = GtkBox::new(Orientation::Vertical, 6);
    root.add_css_class("wa-sidebar");
    root.set_size_request(280, -1);

    let hdr = GtkBox::new(Orientation::Horizontal, 8);
    hdr.set_margin_start(14); hdr.set_margin_end(12); hdr.set_margin_top(10); hdr.set_margin_bottom(4);
    let title = Label::new(Some(APP_NAME));
    title.add_css_class("sidebar-title");
    title.set_hexpand(true); title.set_xalign(0.0);
    let more_btn = Button::from_icon_name("wa-more-vert-symbolic");
    more_btn.add_css_class("icon-btn");
    let new_btn = MenuButton::builder().icon_name("wa-new-chat-symbolic").has_frame(false).build();
    new_btn.add_css_class("new-chat-btn");
    new_btn.set_tooltip_text(Some("Obrolan baru"));
    let pop = Popover::new();
    let pbox = GtkBox::new(Orientation::Horizontal, 6);
    let pe = Entry::builder().placeholder_text("628xxx...").build();
    let pb = Button::with_label("Mulai"); pb.add_css_class("auth-btn");
    pbox.append(&pe); pbox.append(&pb); pop.set_child(Some(&pbox));
    let (ui_n, pe_c, pop_c) = (ui.clone(), pe.clone(), pop.clone());
    pb.connect_clicked(move |_| {
        let digits: String = pe_c.text().chars().filter(|c| c.is_ascii_digit()).collect();
        if !digits.is_empty() {
            let jid = format!("{digits}@s.whatsapp.net");
            chat::upsert_contact(&jid, None);
            ui_n.borrow_mut().active_jid = jid;
            contacts::refresh_contacts(&ui_n);
            chat_view::refresh_messages(&ui_n);
            if let Some(e) = &ui_n.borrow().entry { e.grab_focus(); }
            pe_c.set_text(""); pop_c.popdown();
        }
    });
    new_btn.set_popover(Some(&pop));
    hdr.append(&title); hdr.append(&more_btn); hdr.append(&new_btn);
    root.append(&hdr);

    let search = SearchEntry::new();
    search.add_css_class("wa-search");
    search.set_placeholder_text(Some("Cari atau mulai obrolan baru"));
    search.set_margin_start(10); search.set_margin_end(10);
    let ui_s = ui.clone();
    search.connect_search_changed(move |e| {
        ui_s.borrow_mut().search_query = e.text().to_lowercase();
        contacts::refresh_contacts(&ui_s);
    });
    root.append(&search);

    let chips = GtkBox::new(Orientation::Horizontal, 6);
    chips.set_margin_start(12); chips.set_margin_end(10); chips.set_margin_bottom(4);
    let (c_all, c_unr, c_grp) = (chip("Semua", true), chip("Belum dibaca", false), chip("Grup", false));
    for (btn, mode) in [(&c_all, FilterMode::All), (&c_unr, FilterMode::Unread), (&c_grp, FilterMode::Group)] {
        let (u, b1, b2, b3) = (ui.clone(), c_all.clone(), c_unr.clone(), c_grp.clone());
        btn.connect_clicked(move |_| {
            u.borrow_mut().filter = mode;
            for (x, m) in [(&b1, FilterMode::All), (&b2, FilterMode::Unread), (&b3, FilterMode::Group)] {
                if m == mode { x.add_css_class("wa-chip-active"); } else { x.remove_css_class("wa-chip-active"); }
            }
            contacts::refresh_contacts(&u);
        });
        chips.append(btn);
    }
    root.append(&chips);

    let list = ListBox::new();
    list.add_css_class("wa-list");
    list.set_selection_mode(SelectionMode::Single);
    let ui_sel = ui.clone();
    list.connect_row_selected(move |_, row| {
        if ui_sel.borrow().rendering_contacts { return; }
        if let Some(r) = row {
            let jid = r.widget_name().to_string();
            if !jid.is_empty() {
                ui_sel.borrow_mut().active_jid = jid;
                chat_view::refresh_messages(&ui_sel);
            }
        }
    });
    ui.borrow_mut().contacts_list = Some(list.clone());
    root.append(&ScrolledWindow::builder().child(&list).vexpand(true).build());
    contacts::refresh_contacts(&ui);
    root
}
