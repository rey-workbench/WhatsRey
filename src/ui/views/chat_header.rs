use gtk4::prelude::*;
use gtk4::{Box as GtkBox, Button, GestureClick, Label, Orientation};
use crate::ui::state::SharedUi;
use super::contact_info;

fn hdr_btn(icon: &str, tip: &str) -> Button {
    let b = Button::from_icon_name(icon);
    b.add_css_class("icon-btn");
    b.set_tooltip_text(Some(tip));
    b
}

pub fn build_chat_header(ui: SharedUi) -> GtkBox {
    let hdr = GtkBox::new(Orientation::Horizontal, 10);
    hdr.add_css_class("wa-chat-hdr");

    let av = Label::new(Some("W"));
    av.add_css_class("avatar-circle");
    av.set_size_request(40, 40);
    av.set_valign(gtk4::Align::Center);

    let info = GtkBox::new(Orientation::Vertical, 1);
    info.set_hexpand(true);
    info.set_valign(gtk4::Align::Center);
    let title = Label::new(Some("Pilih obrolan"));
    title.add_css_class("chat-title"); title.set_xalign(0.0);
    let sub = Label::new(Some(""));
    sub.add_css_class("chat-sub"); sub.set_xalign(0.0);
    info.append(&title); info.append(&sub);

    let click_box = GtkBox::new(Orientation::Horizontal, 10);
    click_box.set_hexpand(true);
    click_box.append(&av); click_box.append(&info);
    let click = GestureClick::new();
    let ui_c = ui.clone();
    click.connect_released(move |_, _, _, _| {
        contact_info::toggle_contact_info(&ui_c);
    });
    click_box.add_controller(click);

    hdr.append(&click_box);
    hdr.append(&hdr_btn("camera-video-symbolic", "Panggilan video"));
    hdr.append(&hdr_btn("call-start-symbolic", "Panggilan suara"));
    hdr.append(&hdr_btn("system-search-symbolic", "Cari pesan"));
    let menu_btn = hdr_btn("view-more-symbolic", "Info kontak");
    let ui_m = ui.clone();
    menu_btn.connect_clicked(move |_| contact_info::toggle_contact_info(&ui_m));
    hdr.append(&menu_btn);

    let mut s = ui.borrow_mut();
    s.chat_avatar = Some(av);
    s.chat_title = Some(title);
    s.chat_sub = Some(sub);
    hdr
}
