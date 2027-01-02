use gtk4::prelude::*;
use gtk4::{Align, Box as GtkBox, Button, Label, Orientation, ScrolledWindow, Separator};
use crate::store::chat;
use crate::ui::state::SharedUi;
use super::contacts;

fn act_btn(icon: &str, label: &str) -> GtkBox {
    let col = GtkBox::new(Orientation::Vertical, 4);
    col.set_halign(Align::Center);
    let b = Button::from_icon_name(icon);
    b.add_css_class("ci-act-circle");
    let l = Label::new(Some(label));
    l.add_css_class("contact-preview");
    col.append(&b); col.append(&l);
    col
}

fn info_row(title: &str, sub: &str, danger: bool) -> Button {
    let b = Button::new();
    b.add_css_class("ci-row");
    let col = GtkBox::new(Orientation::Vertical, 2);
    let t = Label::new(Some(title));
    t.set_xalign(0.0);
    if danger { t.add_css_class("ci-danger"); }
    col.append(&t);
    if !sub.is_empty() {
        let s = Label::new(Some(sub));
        s.add_css_class("contact-preview"); s.set_xalign(0.0);
        col.append(&s);
    }
    b.set_child(Some(&col));
    b
}

pub fn build_contact_info(ui: SharedUi) -> GtkBox {
    let root = GtkBox::new(Orientation::Vertical, 0);
    root.add_css_class("wa-ci");
    root.set_size_request(300, -1);
    root.set_visible(false);
    ui.borrow_mut().ci_box = Some(root.clone());
    root
}

pub fn toggle_contact_info(ui: &SharedUi) {
    let open = {
        let mut s = ui.borrow_mut();
        s.contact_info_open = !s.contact_info_open;
        s.contact_info_open
    };
    if let Some(b) = ui.borrow().ci_box.clone() { b.set_visible(open); }
    if open { refresh_contact_info(ui); }
}

pub fn refresh_contact_info(ui: &SharedUi) {
    let (jid, root) = {
        let s = ui.borrow();
        let Some(b) = s.ci_box.clone() else { return; };
        if !s.contact_info_open { return; }
        (s.active_jid.clone(), b)
    };
    while let Some(c) = root.first_child() { root.remove(&c); }

    let hdr = GtkBox::new(Orientation::Horizontal, 10);
    hdr.add_css_class("wa-chat-hdr");
    let close = Button::from_icon_name("window-close-symbolic");
    close.add_css_class("icon-btn");
    let ui_c = ui.clone();
    close.connect_clicked(move |_| toggle_contact_info(&ui_c));
    let ht = Label::new(Some("Info kontak"));
    ht.add_css_class("chat-title");
    hdr.append(&close); hdr.append(&ht);
    root.append(&hdr);

    let body = GtkBox::new(Orientation::Vertical, 12);
    body.set_margin_top(18); body.set_margin_bottom(18);
    let c_opt = chat::get_contacts().into_iter().find(|c| c.jid == jid);
    let name = c_opt.as_ref().map(contacts::display_name).unwrap_or_else(|| jid.clone());
    body.append(&contacts::make_avatar(&name, 96));
    let nl = Label::new(Some(&name)); nl.add_css_class("sidebar-title"); body.append(&nl);
    let jl = Label::new(Some(&jid)); jl.add_css_class("contact-preview"); body.append(&jl);

    let acts = GtkBox::new(Orientation::Horizontal, 24);
    acts.set_halign(Align::Center);
    acts.append(&act_btn("call-start-symbolic", "Suara"));
    acts.append(&act_btn("camera-video-symbolic", "Video"));
    acts.append(&act_btn("system-search-symbolic", "Cari"));
    body.append(&acts);
    body.append(&Separator::new(Orientation::Horizontal));
    body.append(&info_row("Pesan berbintang", "", false));
    body.append(&info_row("Senyapkan notifikasi", "Nonaktif", false));
    body.append(&info_row("Pesan sementara", "Mati", false));
    body.append(&info_row("Enkripsi", "Pesan terenkripsi secara end-to-end.", false));
    body.append(&info_row("Tutup obrolan", "", true));

    root.append(&ScrolledWindow::builder().child(&body).vexpand(true).build());
}
