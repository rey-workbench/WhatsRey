use gtk4::prelude::*;
use gtk4::{Align, Box as GtkBox, Button, Label, ListBox, ListBoxRow, Orientation, ScrolledWindow, SelectionMode};
use crate::store::chat;
use crate::ui::state::SharedUi;
use super::{chat_view, contacts};

fn panel_row(jid: &str, name: &str, sub: &str, time: &str) -> ListBoxRow {
    let row = ListBoxRow::new();
    row.set_widget_name(jid);
    let h = GtkBox::new(Orientation::Horizontal, 10);
    h.set_margin_start(8); h.set_margin_end(8); h.set_margin_top(8); h.set_margin_bottom(8);
    h.append(&contacts::make_avatar(name, 44));
    let mid = GtkBox::new(Orientation::Vertical, 2); mid.set_hexpand(true);
    let top = GtkBox::new(Orientation::Horizontal, 6);
    let nl = Label::new(Some(name)); nl.add_css_class("contact-name"); nl.set_hexpand(true); nl.set_xalign(0.0);
    let tl = Label::new(Some(time)); tl.add_css_class("contact-time");
    top.append(&nl); top.append(&tl);
    let sl = Label::new(Some(sub)); sl.add_css_class("contact-preview"); sl.set_xalign(0.0);
    sl.set_ellipsize(gtk4::pango::EllipsizeMode::End);
    mid.append(&top); mid.append(&sl); h.append(&mid);
    row.set_child(Some(&h));
    row
}

fn build_shell(ui: SharedUi, title: &str, act_ico: &str, has_more: bool, green_act: bool, sec: &str, filter_suf: &str, empty: &str) -> GtkBox {
    let root = GtkBox::new(Orientation::Vertical, 6);
    root.add_css_class("wa-sidebar"); root.set_size_request(320, -1);

    let hdr = GtkBox::new(Orientation::Horizontal, 6);
    hdr.set_margin_top(12); hdr.set_margin_bottom(4); hdr.set_margin_start(16); hdr.set_margin_end(12);
    let ti = Label::new(Some(title)); ti.add_css_class("sidebar-title"); ti.set_hexpand(true); ti.set_xalign(0.0);
    hdr.append(&ti);
    if has_more {
        let bm = Button::from_icon_name("wa-more-vert-symbolic");
        bm.add_css_class("icon-btn"); bm.set_valign(Align::Center);
        hdr.append(&bm);
    }
    let ba = Button::from_icon_name(act_ico);
    ba.add_css_class(if green_act { "new-chat-btn" } else { "icon-btn" }); ba.set_valign(Align::Center);
    hdr.append(&ba);
    root.append(&hdr);

    let sl = Label::new(Some(sec)); sl.add_css_class("contact-preview"); sl.set_xalign(0.0);
    sl.set_margin_start(16); sl.set_margin_top(4);
    root.append(&sl);

    let lb = ListBox::new(); lb.add_css_class("wa-list"); lb.set_selection_mode(SelectionMode::Single);
    let mut shown = 0;
    for c in chat::get_contacts() {
        if !filter_suf.is_empty() && !c.jid.contains(filter_suf) { continue; }
        let name = contacts::display_name(&c);
        lb.append(&panel_row(&c.jid, &name, &c.last_msg, &contacts::fmt_time(c.last_ts)));
        shown += 1;
    }
    if shown == 0 {
        let r = ListBoxRow::new(); r.set_selectable(false);
        let l = Label::new(Some(empty)); l.add_css_class("contact-preview"); l.set_margin_top(24);
        r.set_child(Some(&l)); lb.append(&r);
    }
    lb.connect_row_activated(move |_, row| {
        let jid = row.widget_name().to_string();
        if !jid.is_empty() {
            ui.borrow_mut().active_jid = jid;
            chat_view::refresh_messages(&ui);
        }
    });
    root.append(&ScrolledWindow::builder().child(&lb).vexpand(true).build());
    root
}

pub fn build_calls(ui: SharedUi) -> GtkBox { build_shell(ui, "Panggilan", "wa-call-symbolic", true, true, "Terbaru", "__calls__", "Belum ada riwayat panggilan") }
pub fn build_status(ui: SharedUi) -> GtkBox { build_shell(ui, "Status", "wa-add-circle-symbolic", true, false, "TERBARU", "status@broadcast", "Belum ada pembaruan status") }
pub fn build_channels(ui: SharedUi) -> GtkBox { build_shell(ui, "Saluran", "wa-add-circle-symbolic", false, false, "Saluran diikuti", "@newsletter", "Belum ada saluran") }
pub fn build_communities(ui: SharedUi) -> GtkBox { build_shell(ui, "Komunitas", "wa-add-circle-symbolic", false, false, "Komunitas & Grup", "@g.us", "Belum ada komunitas") }
