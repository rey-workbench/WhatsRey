use gtk4::prelude::*;
use gtk4::{Align, Box as GtkBox, Button, DrawingArea, Entry, Label, Orientation};
use crate::config::APP_NAME;
use crate::ui::state::SharedUi;

fn make_step(num: &str, txt: &str) -> GtkBox {
    let row = GtkBox::new(Orientation::Horizontal, 12);
    let (n, l) = (Label::new(Some(num)), Label::new(Some(txt)));
    n.add_css_class("auth-num");
    l.add_css_class("auth-step");
    l.set_xalign(0.0);
    row.append(&n); row.append(&l);
    row
}

pub fn build_auth_overlay(ui: SharedUi) -> GtkBox {
    let outer = GtkBox::new(Orientation::Vertical, 16);
    outer.add_css_class("auth-bg");
    outer.set_hexpand(true); outer.set_vexpand(true);

    let top = GtkBox::new(Orientation::Horizontal, 8);
    top.set_margin_top(18); top.set_margin_start(28);
    let brand = Label::new(Some(APP_NAME));
    brand.add_css_class("auth-brand");
    top.append(&brand); outer.append(&top);

    let mid = GtkBox::new(Orientation::Vertical, 18);
    mid.set_valign(Align::Center); mid.set_halign(Align::Center); mid.set_vexpand(true);

    let card = GtkBox::new(Orientation::Horizontal, 44);
    card.add_css_class("auth-card");

    let left = GtkBox::new(Orientation::Vertical, 14);
    left.set_valign(Align::Center);
    let ttl = Label::new(Some("Scan to log in"));
    ttl.add_css_class("auth-title"); ttl.set_xalign(0.0);
    left.append(&ttl);
    left.append(&make_step("1", "Open WhatsApp on your phone"));
    left.append(&make_step("2", "Tap Linked devices > Link a device"));
    left.append(&make_step("3", "Point your phone at this screen"));

    let ph_box = GtkBox::new(Orientation::Horizontal, 6);
    ph_box.set_visible(false);
    let ep = Entry::builder().placeholder_text("628xxx...").build();
    ep.add_css_class("auth-entry");
    let bp = Button::with_label("Next");
    bp.add_css_class("auth-btn");
    ph_box.append(&ep); ph_box.append(&bp);
    let lnk = Button::with_label("Log in with phone number >");
    lnk.add_css_class("auth-link"); lnk.set_halign(Align::Start);
    let ph_c = ph_box.clone();
    lnk.connect_clicked(move |_| ph_c.set_visible(!ph_c.is_visible()));
    left.append(&lnk); left.append(&ph_box);

    let right = GtkBox::new(Orientation::Vertical, 8);
    right.set_valign(Align::Center);
    let qr = DrawingArea::builder().content_width(230).content_height(230).build();
    let status = Label::new(Some("Connecting..."));
    status.add_css_class("auth-foot");
    right.append(&qr); right.append(&status);

    card.append(&left); card.append(&right);
    mid.append(&card);
    let foot = Label::new(Some("Your personal messages are end-to-end encrypted"));
    foot.add_css_class("auth-foot");
    mid.append(&foot);
    outer.append(&mid);

    let mut s = ui.borrow_mut();
    s.qr_area = Some(qr);
    s.status_lbl = Some(status);
    outer
}
