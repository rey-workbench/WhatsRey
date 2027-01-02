use gtk4::prelude::*;
use gtk4::{Box as GtkBox, Button, Entry, Label, MenuButton, Orientation};
use crate::store::chat;
use crate::ui::state::SharedUi;
use crate::wa::UiCmd;
use super::{attach, chat_view, contacts, emoji};

pub fn clear_reply(ui: &SharedUi) {
    let mut s = ui.borrow_mut();
    s.reply = None;
    if let Some(b) = &s.reply_bar { b.set_visible(false); }
}

fn do_send(ui: &SharedUi) {
    let (jid, txt, tx, quoted) = {
        let s = ui.borrow();
        let Some(e) = s.entry.as_ref() else { return; };
        let t = e.text().to_string();
        if t.trim().is_empty() || s.active_jid.is_empty() { return; }
        e.set_text("");
        (s.active_jid.clone(), t, s.cmd_tx.clone(), s.reply.as_ref().map(|r| r.id.clone()))
    };
    let ts = std::time::SystemTime::now().duration_since(std::time::UNIX_EPOCH).map(|d| d.as_secs() as i64).unwrap_or(0);
    let id = format!("3EB0{:08X}", (ts as u32) ^ 0x5A3C_91E7);
    chat::add_message(&jid, &id, true, ts, 2, &txt);
    let _ = tx.send(UiCmd::SendText { jid, id, text: txt, quoted });
    clear_reply(ui);
    contacts::refresh_contacts(ui);
    chat_view::refresh_messages(ui);
}

pub fn build_composer(ui: SharedUi) -> GtkBox {
    let wrap = GtkBox::new(Orientation::Vertical, 0);
    wrap.add_css_class("wa-composer-wrap");

    let rbar = GtkBox::new(Orientation::Horizontal, 8);
    rbar.add_css_class("wa-reply-bar");
    rbar.set_visible(false);
    let rcol = GtkBox::new(Orientation::Vertical, 1);
    rcol.set_hexpand(true);
    let rtitle = Label::new(Some(""));
    rtitle.add_css_class("quote-who-me"); rtitle.set_xalign(0.0);
    let rprev = Label::new(Some(""));
    rprev.add_css_class("quote-txt"); rprev.set_xalign(0.0); rprev.set_ellipsize(gtk4::pango::EllipsizeMode::End);
    rcol.append(&rtitle); rcol.append(&rprev);
    let rclose = Button::from_icon_name("wa-close-symbolic");
    rclose.add_css_class("icon-btn");
    let ui_rc = ui.clone();
    rclose.connect_clicked(move |_| clear_reply(&ui_rc));
    rbar.append(&rcol); rbar.append(&rclose);
    wrap.append(&rbar);

    let pill = GtkBox::new(Orientation::Horizontal, 6);
    pill.add_css_class("wa-composer-pill");
    let attach = Button::from_icon_name("wa-attach-symbolic");
    attach.add_css_class("icon-btn"); attach.set_tooltip_text(Some("Lampirkan"));
    let ui_a = ui.clone();
    attach.connect_clicked(move |b| {
        let win = b.root().and_then(|r| r.downcast::<gtk4::Window>().ok());
        attach::open_picker(win.as_ref(), ui_a.clone());
    });

    let emo_btn = MenuButton::builder().icon_name("wa-mood-symbolic").has_frame(false).build();
    emo_btn.add_css_class("icon-btn"); emo_btn.set_tooltip_text(Some("Emoji"));
    emo_btn.set_popover(Some(&emoji::build_emoji_popover(ui.clone())));

    let entry = Entry::builder().placeholder_text("Ketik pesan").hexpand(true).build();
    entry.add_css_class("wa-composer-entry");
    let send = Button::from_icon_name("wa-send-symbolic");
    send.add_css_class("icon-btn"); send.set_tooltip_text(Some("Kirim"));

    let ui_e = ui.clone();
    entry.connect_activate(move |_| do_send(&ui_e));
    let ui_t = ui.clone();
    entry.connect_changed(move |e| {
        let s = ui_t.borrow();
        if !s.active_jid.is_empty() {
            let _ = s.cmd_tx.send(UiCmd::ChatState { jid: s.active_jid.clone(), composing: !e.text().is_empty() });
        }
    });
    let ui_s = ui.clone();
    send.connect_clicked(move |_| do_send(&ui_s));

    pill.append(&attach); pill.append(&emo_btn); pill.append(&entry); pill.append(&send);
    wrap.append(&pill);

    let mut s = ui.borrow_mut();
    s.reply_bar = Some(rbar);
    s.reply_title = Some(rtitle);
    s.reply_preview = Some(rprev);
    s.entry = Some(entry);
    wrap
}
