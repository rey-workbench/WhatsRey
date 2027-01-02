use gtk4::prelude::*;
use gtk4::{FileChooserAction, FileChooserNative, ResponseType, Window};
use crate::ui::state::SharedUi;

pub fn open_picker(parent: Option<&Window>, ui: SharedUi) {
    let dlg = FileChooserNative::new(Some("Pilih file"), parent, FileChooserAction::Open, Some("Pilih"), Some("Batal"));
    dlg.connect_response(move |d, resp| {
        if resp == ResponseType::Accept {
            if let Some(path) = d.file().and_then(|f| f.path()) {
                let jid = ui.borrow().active_jid.clone();
                if !jid.is_empty() { crate::log_dev!("attach", "selected {} for {jid}", path.display()); }
            }
        }
        d.destroy();
    });
    dlg.show();
}
