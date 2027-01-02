use gtk4::prelude::*;
use gtk4::{Align, Box as GtkBox, DrawingArea, Label, Orientation};
use crate::ui::state::SharedUi;

pub fn build_auth_overlay(ui: SharedUi) -> GtkBox {
    let wrap = GtkBox::new(Orientation::Vertical, 12);
    wrap.set_halign(Align::Center);
    wrap.set_valign(Align::Center);
    wrap.set_visible(false);

    let card = GtkBox::new(Orientation::Vertical, 10);
    card.add_css_class("wa-auth-card");
    card.set_halign(Align::Center);

    let title = Label::new(Some("Tautkan dengan WhatsApp"));
    let qr = DrawingArea::builder().content_width(240).content_height(240).build();
    let status = Label::new(Some("Menghubungkan..."));

    card.append(&title);
    card.append(&qr);
    card.append(&status);
    wrap.append(&card);

    let mut s = ui.borrow_mut();
    s.auth_box = Some(wrap.clone());
    s.qr_area = Some(qr);
    s.status_lbl = Some(status);
    wrap
}
