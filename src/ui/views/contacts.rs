use gtk4::prelude::*;
use gtk4::{Box as GtkBox, Label, ListBoxRow, Orientation};
use crate::store::chat::{self, Contact};
use crate::ui::state::{FilterMode, SharedUi};

pub fn fmt_time(ts: i64) -> String {
    if ts <= 0 { return String::new(); }
    gtk4::glib::DateTime::from_unix_local(ts).ok().and_then(|d| d.format("%H:%M").ok()).map(|s| s.to_string()).unwrap_or_default()
}

pub fn display_name(c: &Contact) -> String {
    if !c.name.is_empty() { return c.name.clone(); }
    c.jid.split('@').next().unwrap_or(&c.jid).to_string()
}

pub fn make_avatar(name: &str, size: i32) -> Label {
    let ch = name.chars().next().unwrap_or('?').to_uppercase().to_string();
    let lbl = Label::new(Some(&ch));
    lbl.add_css_class("avatar-circle");
    lbl.set_size_request(size, size);
    lbl.set_halign(gtk4::Align::Center);
    lbl.set_valign(gtk4::Align::Center);
    lbl
}

pub fn refresh_contacts(ui: &SharedUi) {
    let (list, filter, q, active, connected) = {
        let mut s = ui.borrow_mut();
        let Some(l) = s.contacts_list.clone() else { return; };
        s.rendering_contacts = true;
        (l, s.filter, s.search_query.clone(), s.active_jid.clone(), s.connected)
    };
    while let Some(c) = list.first_child() { list.remove(&c); }
    let items = chat::get_contacts();
    if items.is_empty() && q.is_empty() {
        if !connected {
            for _ in 0..6 {
                let row = ListBoxRow::new(); row.set_selectable(false);
                let shim = GtkBox::new(Orientation::Horizontal, 0); shim.add_css_class("shimmer-row");
                row.set_child(Some(&shim)); list.append(&row);
            }
        } else {
            let row = ListBoxRow::new(); row.set_selectable(false);
            let lbl = Label::new(Some("Belum ada obrolan — klik + untuk mulai"));
            lbl.add_css_class("contact-preview"); lbl.set_margin_top(28);
            row.set_child(Some(&lbl)); list.append(&row);
        }
        ui.borrow_mut().rendering_contacts = false;
        return;
    }
    let mut sel_row: Option<ListBoxRow> = None;
    for c in items {
        if filter == FilterMode::Unread && c.unread <= 0 { continue; }
        if filter == FilterMode::Group && !c.jid.ends_with("@g.us") { continue; }
        let name = display_name(&c);
        if !q.is_empty() && !name.to_lowercase().contains(&q) && !c.jid.to_lowercase().contains(&q) { continue; }
        let row = ListBoxRow::new();
        row.set_widget_name(&c.jid);
        let h = GtkBox::new(Orientation::Horizontal, 10);
        h.set_margin_start(8); h.set_margin_end(8); h.set_margin_top(8); h.set_margin_bottom(8);
        h.append(&make_avatar(&name, 44));

        let mid = GtkBox::new(Orientation::Vertical, 2);
        mid.set_hexpand(true);
        let top = GtkBox::new(Orientation::Horizontal, 6);
        let nl = Label::new(Some(&name));
        nl.add_css_class("contact-name"); nl.set_hexpand(true); nl.set_xalign(0.0); nl.set_ellipsize(gtk4::pango::EllipsizeMode::End);
        let tl = Label::new(Some(&fmt_time(c.last_ts)));
        tl.add_css_class("contact-time");
        top.append(&nl); top.append(&tl);

        let bot = GtkBox::new(Orientation::Horizontal, 6);
        let prev_txt = if let Some(r) = c.last_msg.strip_prefix("[IMG:") {
            let cap = r.split_once(']').map(|(_, c)| c).unwrap_or("");
            if cap.is_empty() { "📷 Foto".to_string() } else { format!("📷 {cap}") }
        } else { c.last_msg.clone() };
        let pl = Label::new(Some(&prev_txt));
        pl.add_css_class("contact-preview"); pl.set_hexpand(true); pl.set_xalign(0.0); pl.set_ellipsize(gtk4::pango::EllipsizeMode::End);
        bot.append(&pl);
        if c.unread > 0 {
            let ub = Label::new(Some(&c.unread.to_string()));
            ub.add_css_class("unread-badge");
            bot.append(&ub);
        }
        mid.append(&top); mid.append(&bot);
        h.append(&mid);
        row.set_child(Some(&h));
        if c.jid == active { sel_row = Some(row.clone()); }
        list.append(&row);
    }
    if let Some(r) = sel_row { list.select_row(Some(&r)); }
    ui.borrow_mut().rendering_contacts = false;
}
