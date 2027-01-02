use std::path::{Path, PathBuf};
use gtk4::prelude::*;
use gtk4::{Box as GtkBox, Button, Entry, Label, Orientation, Picture, Window};
use crate::store::chat;
use crate::ui::state::SharedUi;
use crate::wa::UiCmd;
use super::{chat_view, contacts};

fn is_image(p: &Path) -> bool {
    let ext = p.extension().and_then(|e| e.to_str()).unwrap_or("").to_lowercase();
    matches!(ext.as_str(), "png" | "jpg" | "jpeg" | "webp" | "gif")
}

pub fn show(parent: Option<&Window>, ui: SharedUi, path: PathBuf) {
    let win = Window::builder().title("Kirim Media").default_width(480).default_height(420).build();
    if let Some(p) = parent { win.set_transient_for(Some(p)); }
    let root = GtkBox::new(Orientation::Vertical, 10);
    root.set_margin_start(14); root.set_margin_end(14); root.set_margin_top(14); root.set_margin_bottom(14);

    if is_image(&path) {
        let pic = Picture::for_filename(&path);
        pic.set_vexpand(true); pic.set_can_shrink(true);
        root.append(&pic);
    } else {
        let name = path.file_name().and_then(|n| n.to_str()).unwrap_or("file");
        let lbl = Label::new(Some(&format!("Dokumen: {name}")));
        lbl.set_vexpand(true);
        root.append(&lbl);
    }

    let row = GtkBox::new(Orientation::Horizontal, 8);
    let cap = Entry::builder().placeholder_text("Tambah keterangan...").hexpand(true).build();
    let cancel = Button::with_label("Batal");
    let send = Button::with_label("Kirim");
    { let w = win.clone(); cancel.connect_clicked(move |_| w.close()); }
    {
        let (w, c, p) = (win.clone(), cap.clone(), path.clone());
        send.connect_clicked(move |_| {
            let (jid, tx) = { let s = ui.borrow(); (s.active_jid.clone(), s.cmd_tx.clone()) };
            if !jid.is_empty() {
                let ts = std::time::SystemTime::now().duration_since(std::time::UNIX_EPOCH).map(|d| d.as_secs() as i64).unwrap_or(0);
                let id = format!("3EB0{:08X}", (ts as u32) ^ 0x5A3C_91E7);
                let caption = c.text().to_string();
                let label = if is_image(&p) {
                    format!("[IMG:{}]{caption}", p.display())
                } else if caption.is_empty() {
                    format!("[Media] {}", p.file_name().and_then(|n| n.to_str()).unwrap_or("file"))
                } else { caption.clone() };
                chat::add_message(&jid, &id, true, ts, 2, &label);
                let _ = tx.send(UiCmd::SendMedia { jid, id, path: p.to_string_lossy().into_owned(), caption });
                contacts::refresh_contacts(&ui);
                chat_view::refresh_messages(&ui);
            }
            w.close();
        });
    }
    row.append(&cap); row.append(&cancel); row.append(&send);
    root.append(&row);
    win.set_child(Some(&root));
    win.present();
}
