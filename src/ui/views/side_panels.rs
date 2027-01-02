use gtk4::prelude::*;
use gtk4::{Align, Box as GtkBox, Button, Label, Orientation, Separator};
use crate::config::{APP_NAME, APP_VER};
use crate::ui::state::SharedUi;
use crate::wa::UiCmd;

pub fn build_empty_panel(title: &str, subtitle: &str) -> GtkBox {
    let root = GtkBox::new(Orientation::Vertical, 10);
    root.add_css_class("wa-sidebar");
    root.set_size_request(280, -1);
    let hdr = Label::new(Some(title));
    hdr.add_css_class("sidebar-title"); hdr.set_xalign(0.0);
    hdr.set_margin_start(16); hdr.set_margin_top(14); hdr.set_margin_bottom(8);
    root.append(&hdr);
    root.append(&Separator::new(Orientation::Horizontal));

    let msg = Label::new(Some(subtitle));
    msg.add_css_class("contact-preview");
    msg.set_vexpand(true); msg.set_valign(Align::Center); msg.set_halign(Align::Center);
    msg.set_wrap(true);
    root.append(&msg);
    root
}

pub fn build_settings_panel(ui: SharedUi) -> GtkBox {
    let root = GtkBox::new(Orientation::Vertical, 8);
    root.add_css_class("wa-sidebar");
    root.set_size_request(280, -1);
    let hdr = Label::new(Some("Pengaturan"));
    hdr.add_css_class("sidebar-title"); hdr.set_xalign(0.0);
    hdr.set_margin_start(16); hdr.set_margin_top(14); hdr.set_margin_bottom(8);
    root.append(&hdr);
    root.append(&Separator::new(Orientation::Horizontal));

    let b_priv = Button::with_label("Toggle Privacy Blur");
    b_priv.add_css_class("ci-row");
    let ui_p = ui.clone();
    b_priv.connect_clicked(move |_| {
        let mut s = ui_p.borrow_mut();
        s.privacy_blur = !s.privacy_blur;
    });

    let b_out = Button::with_label("Keluar / Reset Sesi");
    b_out.add_css_class("ci-row"); b_out.add_css_class("ci-danger");
    b_out.connect_clicked(move |_| { let _ = ui.borrow().cmd_tx.send(UiCmd::Reset); });

    let ver = Label::new(Some(&format!("{APP_NAME} v{APP_VER} (Pure Rust)")));
    ver.add_css_class("contact-preview");
    ver.set_margin_top(16);

    root.append(&b_priv);
    root.append(&b_out);
    root.append(&ver);
    root
}
