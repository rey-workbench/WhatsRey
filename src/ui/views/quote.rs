use gtk4::prelude::*;
use gtk4::{Box as GtkBox, GestureClick, Label, Orientation};
use crate::ui::state::SharedUi;

pub fn build_quote(ui: &SharedUi, quoted_text: &str, from_me: bool, peer_name: &str) -> GtkBox {
    let q = GtkBox::new(Orientation::Vertical, 2);
    q.add_css_class("bubble-quote");
    if !from_me { q.add_css_class("bubble-quote-peer"); }

    let who = Label::new(Some(if from_me { "Anda" } else { peer_name }));
    who.add_css_class(if from_me { "quote-who-me" } else { "quote-who-them" });
    who.set_xalign(0.0);

    let txt = Label::new(Some(quoted_text));
    txt.add_css_class("quote-txt");
    txt.set_xalign(0.0);
    txt.set_ellipsize(gtk4::pango::EllipsizeMode::End);
    txt.set_max_width_chars(36);

    q.append(&who);
    q.append(&txt);

    let click = GestureClick::new();
    let ui_c = ui.clone();
    let target = quoted_text.to_string();
    click.connect_released(move |_, _, _, _| {
        if let Some(cb) = ui_c.borrow().chat_box.clone() {
            let mut child = cb.first_child();
            while let Some(w) = child {
                if w.widget_name().as_str() == target {
                    w.grab_focus();
                    break;
                }
                child = w.next_sibling();
            }
        }
    });
    q.add_controller(click);
    q
}
