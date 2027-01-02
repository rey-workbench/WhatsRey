use gtk4::prelude::*;
use gtk4::{Align, Box as GtkBox, DrawingArea, EventControllerMotion, GestureClick, Label, MenuButton, Orientation, Picture, Window};
use crate::store::chat::ChatMsg;
use crate::ui::state::SharedUi;
use super::{contacts, format, image_viewer, multi_select, msg_actions, quote};

fn draw_ticks(status: i32) -> DrawingArea {
    let da = DrawingArea::builder().content_width(16).content_height(12).valign(Align::Center).build();
    da.set_draw_func(move |_, cr, _, _| {
        if status >= 4 { cr.set_source_rgb(0.325, 0.741, 0.922); } else { cr.set_source_rgba(0.682, 0.729, 0.757, 0.85); }
        cr.set_line_width(1.5);
        cr.move_to(1.5, 6.5); cr.line_to(4.5, 9.5); cr.line_to(10.0, 3.0);
        let _ = cr.stroke();
        if status >= 3 {
            cr.move_to(5.5, 6.5); cr.line_to(8.5, 9.5); cr.line_to(14.0, 3.0);
            let _ = cr.stroke();
        }
    });
    da
}

pub fn build_bubble(ui: &SharedUi, m: &ChatMsg, peer_name: &str) -> GtkBox {
    let outer = GtkBox::new(Orientation::Vertical, 2);
    outer.set_widget_name(&m.id);
    outer.set_halign(if m.from_me { Align::End } else { Align::Start });

    let row = GtkBox::new(Orientation::Horizontal, 4);
    let card = GtkBox::new(Orientation::Vertical, 3);
    card.add_css_class(if m.from_me { "bubble-me" } else { "bubble-them" });

    if !m.quoted.is_empty() {
        card.append(&quote::build_quote(ui, &m.quoted, m.from_me, peer_name));
    }

    let is_del = m.text == "Pesan ini dihapus";
    if let Some(rest) = m.text.strip_prefix("[IMG:") {
        if let Some((path_s, cap)) = rest.split_once(']') {
            let pic = Picture::for_filename(path_s);
            pic.set_size_request(300, 200); pic.set_can_shrink(true);
            pic.add_css_class("bubble-img");
            pic.set_overflow(gtk4::Overflow::Hidden);
            pic.set_cursor_from_name(Some("pointer"));
            let p_buf = std::path::PathBuf::from(path_s);
            let gc = GestureClick::new();
            let pic_c = pic.clone();
            gc.connect_released(move |_, _, _, _| {
                let win = pic_c.root().and_then(|r| r.downcast::<Window>().ok());
                image_viewer::show(win.as_ref(), &p_buf);
            });
            pic.add_controller(gc);
            card.append(&pic);
            if !cap.is_empty() {
                let body = Label::new(None);
                body.set_markup(&format::to_pango(cap));
                body.add_css_class("bubble-text"); body.set_wrap(true); body.set_max_width_chars(48); body.set_xalign(0.0);
                card.append(&body);
            }
        }
    } else {
        let body = Label::new(None);
        if is_del { body.set_text(&m.text); } else { body.set_markup(&format::to_pango(&m.text)); }
        body.add_css_class(if is_del { "msg-deleted" } else { "bubble-text" });
        body.set_wrap(true); body.set_max_width_chars(48); body.set_xalign(0.0); body.set_selectable(true);
        card.append(&body);
    }

    let meta = GtkBox::new(Orientation::Horizontal, 4);
    meta.set_halign(Align::End);
    let tl = Label::new(Some(&contacts::fmt_time(m.ts)));
    tl.add_css_class("bubble-time");
    meta.append(&tl);
    if m.from_me { meta.append(&draw_ticks(m.status)); }
    card.append(&meta);

    let act = MenuButton::builder().icon_name("pan-down-symbolic").has_frame(false).valign(Align::Center).build();
    act.add_css_class("icon-btn");
    act.set_opacity(0.0);
    act.set_popover(Some(&msg_actions::build_msg_popover(ui, m, peer_name)));

    let mc = EventControllerMotion::new();
    { let a = act.clone(); mc.connect_enter(move |_, _, _| a.set_opacity(1.0)); }
    { let a = act.clone(); mc.connect_leave(move |_| if !a.popover().is_some_and(|p| p.is_visible()) { a.set_opacity(0.0); }); }
    row.add_controller(mc);
    let rc = GestureClick::new(); rc.set_button(3);
    { let a = act.clone(); rc.connect_pressed(move |_, _, _, _| a.popup()); }
    card.add_controller(rc);

    if multi_select::is_active() { row.append(&multi_select::make_check(&m.id)); }
    if m.from_me { row.append(&act); row.append(&card); } else { row.append(&card); row.append(&act); }
    outer.append(&row);

    if !m.reaction.is_empty() {
        let rp = Label::new(Some(&m.reaction));
        rp.add_css_class("react-pill");
        rp.set_halign(if m.from_me { Align::End } else { Align::Start });
        outer.append(&rp);
    }
    outer
}
