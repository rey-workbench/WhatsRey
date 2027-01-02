use gtk4::prelude::*;
use gtk4::{Align, Box as GtkBox, Button, Image, Label, Orientation, ScrolledWindow, SearchEntry};
use crate::config::APP_NAME;
use crate::ui::state::SharedUi;
use crate::wa::UiCmd;
use super::{contacts, settings_sub};

fn make_item(icon: &str, title: &str, sub: &str, danger: bool) -> Button {
    let b = Button::new();
    b.set_widget_name(title);
    b.add_css_class("ci-row");
    let hb = GtkBox::new(Orientation::Horizontal, 16);
    let im = Image::from_icon_name(icon);
    im.set_pixel_size(22); im.set_valign(Align::Center);
    im.add_css_class(if danger { "ci-danger" } else { "contact-preview" });
    let vb = GtkBox::new(Orientation::Vertical, 2);
    vb.set_hexpand(true); vb.set_valign(Align::Center);
    let lt = Label::new(Some(title));
    lt.add_css_class(if danger { "ci-danger" } else { "chat-title" }); lt.set_xalign(0.0);
    vb.append(&lt);
    if !sub.is_empty() {
        let ls = Label::new(Some(sub));
        ls.add_css_class("contact-preview"); ls.set_xalign(0.0);
        ls.set_ellipsize(gtk4::pango::EllipsizeMode::End);
        vb.append(&ls);
    }
    hb.append(&im); hb.append(&vb);
    b.set_child(Some(&hb));
    b
}

pub fn build_settings_menu(ui: SharedUi) -> GtkBox {
    let outer = GtkBox::new(Orientation::Vertical, 6);
    outer.add_css_class("wa-sidebar"); outer.set_size_request(320, -1);

    let tit = Label::new(Some(APP_NAME));
    tit.add_css_class("sidebar-title"); tit.set_xalign(0.0);
    tit.set_margin_top(12); tit.set_margin_bottom(4); tit.set_margin_start(16);
    outer.append(&tit);

    let search = SearchEntry::new();
    search.add_css_class("wa-search"); search.set_placeholder_text(Some("Cari"));
    search.set_margin_start(12); search.set_margin_end(12);
    outer.append(&search);

    let vb = GtkBox::new(Orientation::Vertical, 4);
    vb.set_margin_start(8); vb.set_margin_end(8);
    let av = contacts::make_avatar("W", 96);
    av.set_margin_top(12); av.set_margin_bottom(12);
    vb.append(&av);

    let items = [
        ("wa-account-symbolic", "Profil", "Nama, foto profil, nama pengguna"),
        ("wa-key-symbolic", "Akun", "Notifikasi keamanan, info akun"),
        ("wa-lock-symbolic", "Privasi", "Kontak diblokir, pesan sementara"),
        ("wa-chat-symbolic", "Chat", "Tema, wallpaper, pengaturan obrolan"),
        ("wa-notif-symbolic", "Notifikasi", "Pesan, grup, telepon, suara"),
        ("wa-keyboard-symbolic", "Pintasan keyboard", "Tindakan cepat"),
        ("emblem-system-symbolic", "Addons", "Privasi blur, kunci layar, tema, log"),
    ];
    for (ico, t, s) in items {
        let b = make_item(ico, t, s, false);
        let u = ui.clone();
        b.connect_clicked(move |_| settings_sub::open_sub(&u, t));
        vb.append(&b);
    }
    let b_out = make_item("wa-logout-symbolic", "Logout", "", true);
    b_out.connect_clicked(move |_| { let _ = ui.borrow().cmd_tx.send(UiCmd::Reset); });
    vb.append(&b_out);

    let vb_c = vb.clone();
    search.connect_search_changed(move |e| {
        let q = e.text().to_lowercase();
        let mut child = vb_c.first_child();
        while let Some(w) = child {
            let name = w.widget_name().to_lowercase();
            if !name.is_empty() && name != "gtklabel" {
                w.set_visible(q.is_empty() || name.contains(&q));
            }
            child = w.next_sibling();
        }
    });

    outer.append(&ScrolledWindow::builder().child(&vb).vexpand(true).build());
    outer
}
