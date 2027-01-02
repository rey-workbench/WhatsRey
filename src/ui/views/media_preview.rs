use std::path::{Path, PathBuf};
use gtk4::prelude::*;
use gtk4::{Align, Box as GtkBox, Button, Entry, Image, Label, Orientation, Overflow, Picture, Window};
use crate::store::chat;
use crate::ui::state::SharedUi;
use crate::wa::UiCmd;
use super::{chat_view, contacts};

fn is_image(p: &Path) -> bool {
    let ext = p.extension().and_then(|e| e.to_str()).unwrap_or("").to_lowercase();
    matches!(ext.as_str(), "png" | "jpg" | "jpeg" | "webp" | "gif")
}

fn fmt_meta(p: &Path) -> String {
    let ext = p.extension().and_then(|e| e.to_str()).unwrap_or("FILE").to_uppercase();
    let sz = std::fs::metadata(p).map(|m| m.len()).unwrap_or(0);
    if sz >= 1024 * 1024 { format!("{:.1} MB - {ext}", sz as f64 / 1048576.0) }
    else { format!("{} kB - {ext}", (sz + 1023) / 1024) }
}

pub fn show(parent: Option<&Window>, ui: SharedUi, path: PathBuf) {
    let base = path.file_name().and_then(|n| n.to_str()).unwrap_or("file").to_string();
    let win = Window::builder().title(&base).default_width(620).default_height(440).modal(true).build();
    if let Some(p) = parent { win.set_transient_for(Some(p)); }
    win.add_css_class("wa-preview-win");

    let vb = GtkBox::new(Orientation::Vertical, 12);
    vb.set_margin_top(12); vb.set_margin_bottom(14); vb.set_margin_start(16); vb.set_margin_end(16);

    let top = GtkBox::new(Orientation::Horizontal, 8);
    let bx = Button::from_icon_name("window-close-symbolic"); bx.add_css_class("icon-btn");
    { let w = win.clone(); bx.connect_clicked(move |_| w.close()); }
    let lt = Label::new(Some(&base)); lt.set_hexpand(true); lt.add_css_class("chat-title");
    top.append(&bx); top.append(&lt); vb.append(&top);

    let mid = GtkBox::new(Orientation::Vertical, 8);
    mid.set_vexpand(true); mid.set_valign(Align::Center); mid.set_halign(Align::Center);
    if is_image(&path) {
        let pic = Picture::for_filename(&path);
        pic.set_size_request(360, 220); pic.add_css_class("bubble-img"); pic.set_overflow(Overflow::Hidden);
        mid.append(&pic);
    } else {
        mid.add_css_class("preview-card");
        let ico = Image::from_icon_name("text-x-generic-symbolic"); ico.set_pixel_size(56);
        let l1 = Label::new(Some("Pratinjau tidak tersedia")); l1.add_css_class("chat-title");
        let l2 = Label::new(Some(&fmt_meta(&path))); l2.add_css_class("chat-sub");
        mid.append(&ico); mid.append(&l1); mid.append(&l2);
    }
    vb.append(&mid);

    let bot = GtkBox::new(Orientation::Horizontal, 10);
    let cap = Entry::builder().placeholder_text("Tambah keterangan").hexpand(true).build();
    cap.add_css_class("wa-search");
    let bs = Button::from_icon_name("mail-send-symbolic"); bs.add_css_class("send-btn-lg");
    let do_send = {
        let (w, c, p) = (win.clone(), cap.clone(), path.clone());
        move || {
            let (jid, tx) = { let s = ui.borrow(); (s.active_jid.clone(), s.cmd_tx.clone()) };
            if !jid.is_empty() {
                let ts = std::time::SystemTime::now().duration_since(std::time::UNIX_EPOCH).map(|d| d.as_secs() as i64).unwrap_or(0);
                let id = format!("3EB0{:08X}", (ts as u32) ^ 0x5A3C_91E7);
                let caption = c.text().to_string();
                let label = if is_image(&p) { format!("[IMG:{}]{caption}", p.display()) }
                    else if caption.is_empty() { format!("[Media] {}", p.file_name().and_then(|n| n.to_str()).unwrap_or("file")) }
                    else { caption.clone() };
                chat::add_message(&jid, &id, true, ts, 2, &label);
                let _ = tx.send(UiCmd::SendMedia { jid, id, path: p.to_string_lossy().into_owned(), caption });
                contacts::refresh_contacts(&ui); chat_view::refresh_messages(&ui);
            }
            w.close();
        }
    };
    { let f = do_send.clone(); bs.connect_clicked(move |_| f()); }
    cap.connect_activate(move |_| do_send());
    bot.append(&cap); bot.append(&bs); vb.append(&bot);
    win.set_child(Some(&vb));
    win.present();
}
