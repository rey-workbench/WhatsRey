use gtk4::cairo::Context;
use gtk4::prelude::*;
use gtk4::{Align, Box as GtkBox, Button, DrawingArea, Image, Label, Orientation, ProgressBar};
use crate::ui::state::SharedUi;
use crate::wa::UiCmd;

fn rrect(cr: &Context, x: f64, y: f64, w: f64, h: f64, r: f64) {
    cr.new_sub_path();
    cr.arc(x + w - r, y + r, r, -1.5708, 0.0);
    cr.arc(x + w - r, y + h - r, r, 0.0, 1.5708);
    cr.arc(x + r, y + h - r, r, 1.5708, 3.1416);
    cr.arc(x + r, y + r, r, 3.1416, 4.7124);
    cr.close_path();
}

fn draw_bubble(cr: &Context, x: f64, y: f64, w: f64, h: f64, left: bool) {
    rrect(cr, x, y, w, h, 4.0);
    cr.set_source_rgb(0.22, 0.80, 0.58); let _ = cr.fill_preserve();
    cr.set_source_rgb(0.25, 0.34, 0.38); cr.set_line_width(1.2); let _ = cr.stroke();
    cr.move_to(if left { x } else { x + w }, y + h - 4.0);
    cr.line_to(if left { x - 6.0 } else { x + w + 6.0 }, y + h);
    cr.line_to(if left { x + 5.0 } else { x + w - 5.0 }, y + h);
    cr.close_path();
    cr.set_source_rgb(0.22, 0.80, 0.58); let _ = cr.fill_preserve();
    cr.set_source_rgb(0.25, 0.34, 0.38); let _ = cr.stroke();
    cr.set_source_rgba(1.0, 1.0, 1.0, 0.65); cr.set_line_width(1.2);
    cr.move_to(x + 6.0, y + 6.0); cr.line_to(x + w - 6.0, y + 6.0);
    cr.move_to(x + 6.0, y + 11.0); cr.line_to(x + w - 12.0, y + 11.0); let _ = cr.stroke();
}

fn draw_hero(cr: &Context, w: i32, h: i32) {
    cr.translate((w as f64 - 280.0) / 2.0, (h as f64 - 156.0) / 2.0);
    cr.set_source_rgba(0.22, 0.82, 0.65, 0.12);
    let _ = cr.save(); cr.translate(145.0, 86.0); cr.scale(1.65, 0.82);
    cr.arc(0.0, 0.0, 74.0, 0.0, 6.2832); let _ = cr.fill(); let _ = cr.restore();
    let _ = cr.save(); cr.translate(178.0, 76.0); cr.rotate(-0.09);
    rrect(cr, -68.0, -46.0, 136.0, 86.0, 6.0);
    cr.set_source_rgb(0.14, 0.16, 0.16); let _ = cr.fill_preserve();
    cr.set_source_rgb(0.33, 0.42, 0.46); cr.set_line_width(1.3); let _ = cr.stroke();
    rrect(cr, -62.0, -40.0, 124.0, 74.0, 3.0);
    cr.set_source_rgb(0.10, 0.14, 0.13); let _ = cr.fill_preserve();
    cr.set_source_rgba(0.33, 0.42, 0.46, 0.45); cr.set_line_width(1.0); let _ = cr.stroke();
    cr.set_source_rgba(0.55, 0.65, 0.65, 0.55); cr.set_line_width(2.0);
    cr.arc(0.0, -4.0, 11.0, 0.4, 5.9); let _ = cr.stroke();
    cr.arc(0.0, -4.0, 4.5, 0.7, 2.6); let _ = cr.stroke();
    rrect(cr, -78.0, 40.0, 156.0, 7.0, 2.0);
    cr.set_source_rgb(0.18, 0.20, 0.20); let _ = cr.fill_preserve();
    cr.set_source_rgb(0.33, 0.42, 0.46); cr.set_line_width(1.2); let _ = cr.stroke();
    rrect(cr, -74.0, 47.0, 148.0, 5.0, 2.0);
    cr.set_source_rgb(0.18, 0.78, 0.58); let _ = cr.fill(); let _ = cr.restore();
    let _ = cr.save(); cr.translate(56.0, 98.0); cr.rotate(0.16);
    rrect(cr, -17.0, -30.0, 34.0, 60.0, 5.0);
    cr.set_source_rgb(0.14, 0.16, 0.16); let _ = cr.fill_preserve();
    cr.set_source_rgb(0.33, 0.42, 0.46); cr.set_line_width(1.3); let _ = cr.stroke();
    rrect(cr, -13.0, -23.0, 26.0, 46.0, 2.0);
    cr.set_source_rgb(0.10, 0.14, 0.13); let _ = cr.fill_preserve();
    cr.set_source_rgba(0.33, 0.42, 0.46, 0.45); cr.set_line_width(1.0); let _ = cr.stroke();
    rrect(cr, -15.0, 28.0, 30.0, 3.0, 1.5); cr.set_source_rgb(0.18, 0.78, 0.58); let _ = cr.fill(); let _ = cr.restore();
    draw_bubble(cr, 96.0, 52.0, 36.0, 18.0, true);
    draw_bubble(cr, 70.0, 96.0, 34.0, 17.0, false);
}

pub fn build_loading_view(ui: SharedUi) -> GtkBox {
    let root = GtkBox::new(Orientation::Vertical, 0);
    root.add_css_class("load-bg"); root.set_hexpand(true); root.set_vexpand(true);
    let sp1 = GtkBox::new(Orientation::Vertical, 0); sp1.set_vexpand(true); root.append(&sp1);

    let mid = GtkBox::new(Orientation::Vertical, 10); mid.set_halign(Align::Center);
    let da = DrawingArea::builder().content_width(290).content_height(160).build();
    da.set_draw_func(|_, cr, w, h| draw_hero(cr, w, h));
    let pb = ProgressBar::new(); pb.add_css_class("sync-pb");
    pb.set_size_request(360, 3); pb.set_margin_top(14); pb.set_margin_bottom(10); pb.set_fraction(0.25);
    let lbl = Label::new(Some("Loading your chats")); lbl.add_css_class("load-title");
    let enc = GtkBox::new(Orientation::Horizontal, 5); enc.set_halign(Align::Center);
    let li = Image::from_icon_name("wa-lock-symbolic"); li.set_pixel_size(12); li.set_opacity(0.65);
    let lt = Label::new(Some("End-to-end encrypted")); lt.add_css_class("chat-sub");
    enc.append(&li); enc.append(&lt);
    mid.append(&da); mid.append(&pb); mid.append(&lbl); mid.append(&enc);
    root.append(&mid);

    let sp2 = GtkBox::new(Orientation::Vertical, 0); sp2.set_vexpand(true); root.append(&sp2);
    let out = Button::with_label("Log out");
    out.add_css_class("load-out-btn"); out.set_halign(Align::Center); out.set_margin_bottom(42);
    out.connect_clicked(move |_| { let _ = ui.borrow().cmd_tx.send(UiCmd::Reset); });
    root.append(&out);
    root
}
