use gtk4::prelude::*;
use gtk4::{Box as GtkBox, Button, Orientation};
use crate::ui::state::SharedUi;
use crate::wa::UiCmd;

fn rail_btn(icon: &str, tip: &str, active: bool) -> Button {
    let b = Button::from_icon_name(icon);
    b.add_css_class("rail-btn");
    if active { b.add_css_class("rail-active"); }
    b.set_tooltip_text(Some(tip));
    b
}

pub fn build_rail(ui: SharedUi) -> GtkBox {
    let rail = GtkBox::new(Orientation::Vertical, 6);
    rail.add_css_class("wa-rail");
    rail.set_size_request(56, -1);

    let b_chats = rail_btn("wa-chat-symbolic", "Obrolan", true);
    let b_calls = rail_btn("wa-call-symbolic", "Panggilan", false);
    let b_status = rail_btn("wa-status-symbolic", "Status", false);
    let b_chan = rail_btn("wa-channels-symbolic", "Saluran", false);
    let b_groups = rail_btn("wa-communities-symbolic", "Komunitas", false);
    let b_set = rail_btn("wa-account-symbolic", "Pengaturan", false);
    let btns = [b_chats.clone(), b_calls.clone(), b_status.clone(), b_chan.clone(), b_groups.clone(), b_set.clone()];
    let pages = ["chats", "calls", "status", "channels", "communities", "settings"];
    for (i, &page) in pages.iter().enumerate() {
        let (u, all) = (ui.clone(), btns.clone());
        btns[i].connect_clicked(move |_| {
            for (j, b) in all.iter().enumerate() {
                if j == i { b.add_css_class("rail-active"); } else { b.remove_css_class("rail-active"); }
            }
            if let Some(st) = &u.borrow().side_stack { st.set_visible_child_name(page); }
        });
    }
    for b in &btns[..5] { rail.append(b); }

    let spacer = GtkBox::new(Orientation::Vertical, 0);
    spacer.set_vexpand(true);
    rail.append(&spacer);

    let b_lock = rail_btn("wa-lock-symbolic", "Privacy Blur", false);
    let b_reset = rail_btn("wa-logout-symbolic", "Reset Sesi", false);
    let ui_r = ui.clone();
    b_reset.connect_clicked(move |_| { let _ = ui_r.borrow().cmd_tx.send(UiCmd::Reset); });
    b_lock.connect_clicked(move |btn| {
        let mut s = ui.borrow_mut();
        s.privacy_blur = !s.privacy_blur;
        if s.privacy_blur { btn.add_css_class("rail-active"); } else { btn.remove_css_class("rail-active"); }
    });
    rail.append(&b_lock);
    rail.append(&b_set);
    rail.append(&b_reset);
    rail
}
