use gtk4::prelude::*;
use gtk4::{Box as GtkBox, Label, Orientation, Overlay, ScrolledWindow};
use crate::store::chat;
use crate::ui::state::SharedUi;
use super::{bubble, chat_bg, contact_info, contacts};

pub fn build_chat_view(ui: SharedUi) -> Overlay {
    let overlay = Overlay::new();
    overlay.set_vexpand(true);
    overlay.set_child(Some(&chat_bg::build_chat_bg()));

    let chat_box = GtkBox::new(Orientation::Vertical, 4);
    chat_box.set_margin_start(18); chat_box.set_margin_end(18);
    chat_box.set_margin_top(12); chat_box.set_margin_bottom(12);
    chat_box.set_valign(gtk4::Align::End);

    let scroll = ScrolledWindow::builder().child(&chat_box).vexpand(true).build();
    scroll.add_css_class("wa-chat-bg");
    overlay.add_overlay(&scroll);

    let mut s = ui.borrow_mut();
    s.chat_box = Some(chat_box);
    s.chat_scroll = Some(scroll);
    overlay
}

pub fn refresh_messages(ui: &SharedUi) {
    let (jid, chat_box, scroll, title_lbl, sub_lbl, av_lbl) = {
        let s = ui.borrow();
        let Some(cb) = s.chat_box.clone() else { return; };
        (s.active_jid.clone(), cb, s.chat_scroll.clone(), s.chat_title.clone(), s.chat_sub.clone(), s.chat_avatar.clone())
    };
    while let Some(c) = chat_box.first_child() { chat_box.remove(&c); }
    if jid.is_empty() { return; }

    let c_opt = chat::get_contacts().into_iter().find(|c| c.jid == jid);
    let name = c_opt.as_ref().map(contacts::display_name).unwrap_or_else(|| jid.clone());
    if let Some(l) = title_lbl { l.set_text(&name); }
    if let Some(l) = sub_lbl { l.set_text(&jid); }
    if let Some(l) = av_lbl { l.set_text(&name.chars().next().unwrap_or('?').to_uppercase().to_string()); }

    let msgs = chat::get_messages(&jid);
    let mut last_day = -1i64;
    for m in &msgs {
        let day = m.ts / 86400;
        if day != last_day {
            last_day = day;
            let pill = Label::new(Some("Hari Ini"));
            pill.add_css_class("date-pill");
            pill.set_halign(gtk4::Align::Center);
            chat_box.append(&pill);
        }
        chat_box.append(&bubble::build_bubble(ui, m, &name));
    }
    contact_info::refresh_contact_info(ui);
    if let Some(sc) = scroll {
        gtk4::glib::idle_add_local_once(move || {
            let adj = sc.vadjustment();
            adj.set_value(adj.upper());
        });
    }
}
