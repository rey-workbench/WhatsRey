use gtk4::prelude::*;
use gtk4::{Box as GtkBox, Button, Orientation, Popover};
use crate::store::chat::{self, ChatMsg};
use crate::ui::state::{ReplyTarget, SharedUi};
use super::{chat_view, contacts};

pub fn build_msg_popover(ui: &SharedUi, m: &ChatMsg, peer_name: &str) -> Popover {
    let pop = Popover::new();
    let col = GtkBox::new(Orientation::Vertical, 4);

    let rrow = GtkBox::new(Orientation::Horizontal, 2);
    for em in ["👍", "❤️", "😂", "😮", "😢", "🙏"] {
        let b = Button::with_label(em);
        b.add_css_class("icon-btn");
        let (u, p, jid, tid, fm) = (ui.clone(), pop.clone(), m.jid.clone(), m.id.clone(), m.from_me);
        b.connect_clicked(move |_| {
            chat::set_reaction(&tid, em);
            let _ = u.borrow().cmd_tx.send(crate::wa::UiCmd::React { jid: jid.clone(), target_id: tid.clone(), from_me: fm, emoji: em.into() });
            chat_view::refresh_messages(&u);
            p.popdown();
        });
        rrow.append(&b);
    }
    col.append(&rrow);

    let b_reply = Button::with_label("Balas");
    b_reply.add_css_class("msg-menu-item");
    let (ui_r, p_r, id, text, who) = (ui.clone(), pop.clone(), m.id.clone(), m.text.clone(), if m.from_me { "Anda".to_string() } else { peer_name.to_string() });
    b_reply.connect_clicked(move |_| {
        let mut s = ui_r.borrow_mut();
        s.reply = Some(ReplyTarget { id: id.clone(), sender: who.clone(), text: text.clone() });
        if let Some(l) = &s.reply_title { l.set_text(&who); }
        if let Some(l) = &s.reply_preview { l.set_text(&text); }
        if let Some(b) = &s.reply_bar { b.set_visible(true); }
        if let Some(e) = &s.entry { e.grab_focus(); }
        p_r.popdown();
    });
    col.append(&b_reply);

    let b_del_all = Button::with_label("Hapus untuk semua orang");
    b_del_all.add_css_class("msg-menu-item");
    b_del_all.add_css_class("ci-danger");
    let (ui_a, p_a, ajid, aid, afm) = (ui.clone(), pop.clone(), m.jid.clone(), m.id.clone(), m.from_me);
    b_del_all.connect_clicked(move |_| {
        chat::revoke_message(&aid);
        let _ = ui_a.borrow().cmd_tx.send(crate::wa::UiCmd::Revoke { jid: ajid.clone(), target_id: aid.clone(), from_me: afm });
        contacts::refresh_contacts(&ui_a);
        chat_view::refresh_messages(&ui_a);
        p_a.popdown();
    });
    col.append(&b_del_all);

    let b_del = Button::with_label("Hapus untuk saya");
    b_del.add_css_class("msg-menu-item");
    b_del.add_css_class("ci-danger");
    let (ui_d, p_d, del_id) = (ui.clone(), pop.clone(), m.id.clone());
    b_del.connect_clicked(move |_| {
        chat::delete_message(&del_id);
        contacts::refresh_contacts(&ui_d);
        chat_view::refresh_messages(&ui_d);
        p_d.popdown();
    });
    col.append(&b_del);

    pop.set_child(Some(&col));
    pop
}
