use gtk4::prelude::*;
use gtk4::{FileChooserAction, FileChooserNative, ResponseType, Window};
use crate::ui::state::SharedUi;
use super::media_preview;

pub fn open_picker(parent: Option<&Window>, ui: SharedUi) {
    let dlg = FileChooserNative::new(Some("Pilih file"), parent, FileChooserAction::Open, Some("Pilih"), Some("Batal"));
    let p_win = parent.cloned();
    dlg.connect_response(move |d, resp| {
        if resp == ResponseType::Accept {
            if let Some(path) = d.file().and_then(|f| f.path()) {
                if !ui.borrow().active_jid.is_empty() {
                    media_preview::show(p_win.as_ref(), ui.clone(), path);
                }
            }
        }
        d.destroy();
    });
    dlg.show();
}
