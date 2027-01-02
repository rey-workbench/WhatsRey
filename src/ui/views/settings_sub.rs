use gtk4::prelude::*;
use gtk4::{Align, Box as GtkBox, Button, Label, Orientation, ScrolledWindow, Separator, Switch};
use crate::config::APP_NAME;
use crate::ui::state::SharedUi;
use crate::wa::session::WaSession;

fn toggle_row(title: &str, sub: &str, init: bool, on_t: impl Fn(bool) + 'static) -> GtkBox {
    let row = GtkBox::new(Orientation::Horizontal, 10);
    row.set_margin_start(16); row.set_margin_end(16); row.set_margin_top(8); row.set_margin_bottom(8);
    let col = GtkBox::new(Orientation::Vertical, 2); col.set_hexpand(true);
    let t = Label::new(Some(title)); t.add_css_class("chat-title"); t.set_xalign(0.0);
    let s = Label::new(Some(sub)); s.add_css_class("contact-preview"); s.set_xalign(0.0);
    col.append(&t); col.append(&s);
    let sw = Switch::new(); sw.set_active(init); sw.set_valign(Align::Center);
    sw.connect_state_set(move |_, st| { on_t(st); gtk4::glib::Propagation::Proceed });
    row.append(&col); row.append(&sw);
    row
}

fn info_item(title: &str, val: &str) -> GtkBox {
    let col = GtkBox::new(Orientation::Vertical, 2);
    col.set_margin_start(16); col.set_margin_end(16); col.set_margin_top(8); col.set_margin_bottom(8);
    let t = Label::new(Some(title)); t.add_css_class("contact-preview"); t.set_xalign(0.0);
    let v = Label::new(Some(val)); v.add_css_class("chat-title"); v.set_xalign(0.0); v.set_wrap(true);
    col.append(&t); col.append(&v);
    col
}

pub fn build_settings_sub(ui: SharedUi) -> GtkBox {
    let root = GtkBox::new(Orientation::Vertical, 6);
    root.add_css_class("wa-sidebar"); root.set_size_request(320, -1);
    ui.borrow_mut().set_sub_box = Some(root.clone());
    root
}

pub fn open_sub(ui: &SharedUi, page: &str) {
    let Some(root) = ui.borrow().set_sub_box.clone() else { return; };
    while let Some(c) = root.first_child() { root.remove(&c); }

    let hdr = GtkBox::new(Orientation::Horizontal, 10);
    hdr.set_margin_top(12); hdr.set_margin_bottom(4); hdr.set_margin_start(10); hdr.set_margin_end(12);
    let back = Button::from_icon_name("wa-arrow-back-symbolic"); back.add_css_class("icon-btn");
    let u_b = ui.clone();
    back.connect_clicked(move |_| { if let Some(st) = &u_b.borrow().side_stack { st.set_visible_child_name("settings"); } });
    let tit = Label::new(Some(page)); tit.add_css_class("sidebar-title"); tit.set_xalign(0.0);
    hdr.append(&back); hdr.append(&tit);
    root.append(&hdr);
    root.append(&Separator::new(Orientation::Horizontal));

    let body = GtkBox::new(Orientation::Vertical, 4);
    let sess = WaSession::load_or_new();
    match page {
        "Profil" => {
            body.append(&info_item("Nama", APP_NAME));
            body.append(&info_item("Nomor", &format!("+{}", sess.username)));
            body.append(&info_item("Info", "Ada"));
        }
        "Akun" => {
            body.append(&info_item("Enkripsi", "Signal Protocol + Noise XX (Pure Rust)"));
            body.append(&info_item("Device ID", &sess.device.to_string()));
            body.append(&info_item("Registration ID", &sess.reg_id.to_string()));
        }
        "Privasi" | "Addons" => {
            let blur = ui.borrow().privacy_blur;
            let u = ui.clone();
            body.append(&toggle_row("Privacy Blur", "Samarkan pesan & nama saat tidak di-hover", blur, move |v| { u.borrow_mut().privacy_blur = v; }));
            body.append(&info_item("Database", "redb embedded KV (0600)"));
        }
        "Chat" => {
            body.append(&info_item("Tema", "WhatsApp Dark (#161717 / #144d37)"));
            body.append(&info_item("Wallpaper", "Cairo Vector Doodle"));
        }
        "Notifikasi" => {
            body.append(&toggle_row("Suara pesan", "Putar notifikasi saat pesan masuk", true, |_| {}));
            body.append(&toggle_row("Pratinjau pesan", "Tampilkan isi pesan di notifikasi", true, |_| {}));
        }
        "Pintasan keyboard" => {
            body.append(&info_item("Kirim pesan", "Enter"));
            body.append(&info_item("Tutup panel", "Escape"));
            body.append(&info_item("Cari obrolan", "Ctrl + F"));
        }
        _ => {}
    }
    root.append(&ScrolledWindow::builder().child(&body).vexpand(true).build());
    if let Some(st) = &ui.borrow().side_stack { st.set_visible_child_name("set_sub"); }
}
